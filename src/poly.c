#include "poly.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define EPS 0.0002f
static float dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void cross(const float *a, const float *b, float *n) {
  n[0] = a[1] * b[2] - a[2] * b[1];
  n[1] = a[2] * b[0] - a[0] * b[2];
  n[2] = a[0] * b[1] - a[1] * b[0];
}
static bool unit(float *n) {
  float l = sqrtf(dot(n, n));
  if (l < 1e-8f)
    return false;
  for (int k = 0; k < 3; k++)
    n[k] /= l;
  return true;
}
bool poly_plane(const LevelConvex *p, int f, float n[3], float *d) {
  if (f < 0 || f >= p->face_count || p->face[f].count < 3)
    return false;
  const PolyFace *s = &p->face[f];
  float u[3], v[3];
  if (s->count > POLY_FACE_VERTS)
    return false;
  for (int j = 0; j < s->count; j++)
    if (s->index[j] >= p->vertex_count)
      return false;
  const float *a = p->vertex[s->index[0]];
  for (int j = 1; j < s->count - 1; j++) {
    for (int k = 0; k < 3; k++) {
      u[k] = p->vertex[s->index[j]][k] - a[k];
      v[k] = p->vertex[s->index[j + 1]][k] - a[k];
    }
    cross(u, v, n);
    if (unit(n)) {
      *d = dot(n, a);
      return true;
    }
  }
  return false;
}
void poly_bounds(const LevelConvex *p, float lo[3], float hi[3]) {
  for (int k = 0; k < 3; k++) {
    lo[k] = FLT_MAX;
    hi[k] = -FLT_MAX;
  }
  for (int i = 0; i < p->vertex_count; i++)
    for (int k = 0; k < 3; k++) {
      lo[k] = fminf(lo[k], p->vertex[i][k]);
      hi[k] = fmaxf(hi[k], p->vertex[i][k]);
    }
}
bool poly_validate(const LevelConvex *p) {
  if (p->vertex_count < 4 || p->vertex_count > POLY_MAX_VERTS || p->face_count < 4 ||
      p->face_count > POLY_MAX_FACES)
    return false;
  float center[3] = {0};
  bool used[POLY_MAX_VERTS] = {0};
  for (int i = 0; i < p->vertex_count; i++)
    for (int k = 0; k < 3; k++) {
      if (!isfinite(p->vertex[i][k]) || fabsf(p->vertex[i][k]) > LEVEL_MAX_COORD)
        return false;
      center[k] += p->vertex[i][k] / p->vertex_count;
    }
  for (int f = 0; f < p->face_count; f++) {
    const PolyFace *s = &p->face[f];
    float n[3], d;
    if (!poly_plane(p, f, n, &d) || !level_material_valid(s->material) || !level_uv_valid(&s->uv) ||
        dot(n, center) >= d - EPS)
      return false;
    for (int i = 0; i < p->vertex_count; i++)
      if (dot(n, p->vertex[i]) > d + EPS * 4)
        return false;
    for (int j = 0; j < s->count; j++) {
      int a = s->index[j], b = s->index[(j + 1) % s->count], matches = 0;
      used[a] = true;
      if (a == b || fabsf(dot(n, p->vertex[a]) - d) > EPS * 4)
        return false;
      float e[3], v[3], c[3];
      for (int k = 0; k < 3; k++) {
        e[k] = p->vertex[b][k] - p->vertex[a][k];
        v[k] = p->vertex[s->index[(j + 2) % s->count]][k] - p->vertex[b][k];
      }
      if (dot(e, e) < EPS * EPS)
        return false;
      for (int vtx = 0; vtx < s->count; vtx++) {
        float offset[3], left[3];
        for (int k = 0; k < 3; k++)
          offset[k] = p->vertex[s->index[vtx]][k] - p->vertex[a][k];
        cross(e, offset, left);
        if (dot(left, n) < -EPS)
          return false;
      }
      cross(e, v, c);
      if (dot(c, n) < -EPS)
        return false;
      for (int g = 0; g < p->face_count; g++)
        if (g != f) {
          const PolyFace *t = &p->face[g];
          if (t->count > POLY_FACE_VERTS)
            return false;
          for (int z = 0; z < t->count; z++)
            if (t->index[z] == b && t->index[(z + 1) % t->count] == a)
              matches++;
        }
      if (matches != 1)
        return false;
    }
  }
  for (int i = 0; i < p->vertex_count; i++)
    if (!used[i])
      return false;
  return true;
}
static int point(LevelConvex *p, const float v[3]) {
  for (int i = 0; i < p->vertex_count; i++)
    if (fabsf(p->vertex[i][0] - v[0]) + fabsf(p->vertex[i][1] - v[1]) + fabsf(p->vertex[i][2] - v[2]) < EPS)
      return i;
  if (p->vertex_count == POLY_MAX_VERTS)
    return -1;
  memcpy(p->vertex[p->vertex_count], v, 3 * sizeof(float));
  return p->vertex_count++;
}
static bool face_add(LevelConvex *p, const float v[][3], int count, int material, const LevelUV *uv) {
  if (count < 3)
    return true;
  if (count > POLY_FACE_VERTS || p->face_count == POLY_MAX_FACES)
    return false;
  PolyFace f = {.material = (uint16_t)material};
  if (uv)
    f.uv = *uv;
  for (int j = 0; j < count; j++) {
    int i = point(p, v[j]);
    if (i < 0)
      return false;
    if (!f.count || f.index[f.count - 1] != i)
      f.index[f.count++] = (uint16_t)i;
  }
  if (f.count > 1 && f.index[0] == f.index[f.count - 1])
    f.count--;
  if (f.count < 3)
    return true;
  p->face[p->face_count++] = f;
  return true;
}
bool poly_from_brush(const LevelBrush *b, LevelConvex *p) {
  if (b->shape > LS_RAMP_ZN)
    return false;
  memset(p, 0, sizeof *p);
  p->brush_id = b->id;
  float c[8][3];
  for (int i = 0; i < 8; i++) {
    float h = 1, x = (i & 1) ? 1 : 0, z = (i & 4) ? 1 : 0;
    if (b->shape == LS_RAMP_XP)
      h = x;
    if (b->shape == LS_RAMP_XN)
      h = 1 - x;
    if (b->shape == LS_RAMP_ZP)
      h = z;
    if (b->shape == LS_RAMP_ZN)
      h = 1 - z;
    c[i][0] = (i & 1) ? b->max[0] : b->min[0];
    c[i][2] = (i & 4) ? b->max[2] : b->min[2];
    c[i][1] = b->min[1] + ((i & 2) ? h : 0) * (b->max[1] - b->min[1]);
  }
  static const int fi[6][4] = {{5, 1, 3, 7}, {0, 4, 6, 2}, {6, 7, 3, 2},
                               {0, 1, 5, 4}, {4, 5, 7, 6}, {1, 0, 2, 3}};
  for (int f = 0; f < 6; f++) {
    float v[4][3];
    for (int j = 0; j < 4; j++)
      memcpy(v[j], c[fi[f][j]], sizeof v[j]);
    if (!face_add(p, v, 4, b->tex[f], &b->uv[f]))
      return false;
  }
  return poly_validate(p);
}
bool poly_cylinder(LevelConvex *p, const float lo[3], const float hi[3], int axis, int sides, int mat) {
  if (axis < 0 || axis > 2 || sides < 3 || sides > 32 || !level_material_valid(mat))
    return false;
  for (int k = 0; k < 3; k++)
    if (!isfinite(lo[k]) || !isfinite(hi[k]) || hi[k] - lo[k] < 0.025f)
      return false;
  memset(p, 0, sizeof *p);
  int u = (axis + 1) % 3, v = (axis + 2) % 3;
  for (int side = 0; side < 2; side++)
    for (int i = 0; i < sides; i++) {
      float a = (float)i * 6.28318530718f / sides, *q = p->vertex[p->vertex_count++];
      q[axis] = side ? hi[axis] : lo[axis];
      q[u] = (lo[u] + hi[u]) * 0.5f + cosf(a) * (hi[u] - lo[u]) * 0.5f;
      q[v] = (lo[v] + hi[v]) * 0.5f + sinf(a) * (hi[v] - lo[v]) * 0.5f;
    }
  /* The requested dimensions describe the actual brush bounds even for an
   * odd side count (not merely the circumcircle of an inscribed polygon). */
  float actual_lo[3], actual_hi[3];
  poly_bounds(p, actual_lo, actual_hi);
  for (int i = 0; i < p->vertex_count; i++)
    for (int k = 0; k < 3; k++)
      p->vertex[i][k] =
          lo[k] + (p->vertex[i][k] - actual_lo[k]) * (hi[k] - lo[k]) / (actual_hi[k] - actual_lo[k]);
  for (int side = 0; side < 2; side++) {
    PolyFace *f = &p->face[p->face_count++];
    f->material = (uint16_t)mat;
    f->count = (uint16_t)sides;
    for (int i = 0; i < sides; i++)
      f->index[i] = (uint16_t)(side ? sides + i : sides - 1 - i);
  }
  for (int i = 0; i < sides; i++) {
    int j = (i + 1) % sides;
    PolyFace *f = &p->face[p->face_count++];
    f->count = 4;
    f->material = (uint16_t)mat;
    f->index[0] = (uint16_t)i;
    f->index[1] = (uint16_t)j;
    f->index[2] = (uint16_t)(j + sides);
    f->index[3] = (uint16_t)(i + sides);
  }
  return poly_validate(p);
}
/* Keep n dot x <= distance. A new cap closes the cut; source is never mutated.
 */
bool poly_clip(const LevelConvex *s, const float normal[3], float distance, int material, LevelConvex *out) {
  if (!isfinite(distance) || !level_material_valid(material))
    return false;
  for (int k = 0; k < 3; k++)
    if (!isfinite(normal[k]))
      return false;
  float n[3] = {normal[0], normal[1], normal[2]}, len = sqrtf(dot(n, n));
  if (len < 1e-8f)
    return false;
  for (int k = 0; k < 3; k++)
    n[k] /= len;
  distance /= len;
  memset(out, 0, sizeof *out);
  out->brush_id = s->brush_id;
  float cap[POLY_FACE_VERTS][3];
  int nc = 0;
  bool removed = false, kept = false;
  for (int f = 0; f < s->face_count; f++) {
    const PolyFace *face = &s->face[f];
    float v[POLY_FACE_VERTS + 2][3];
    int count = 0;
    for (int j = 0; j < face->count; j++) {
      const float *a = s->vertex[face->index[j]], *b = s->vertex[face->index[(j + 1) % face->count]];
      float da = dot(n, a) - distance, db = dot(n, b) - distance;
      bool ia = da <= EPS, ib = db <= EPS;
      if (ia) {
        if (count >= POLY_FACE_VERTS)
          return false;
        memcpy(v[count++], a, 3 * sizeof(float));
        kept = true;
      } else
        removed = true;
      if ((da > EPS && db < -EPS) || (da < -EPS && db > EPS)) {
        float q[3], t = da / (da - db);
        for (int k = 0; k < 3; k++)
          q[k] = a[k] + t * (b[k] - a[k]);
        if (count >= POLY_FACE_VERTS)
          return false;
        memcpy(v[count++], q, sizeof q);
      }
      (void)ib;
    }
    if (!face_add(out, v, count, face->material, &face->uv))
      return false;
  }
  if (!kept)
    return false;
  if (!removed) {
    *out = *s;
    return true;
  }
  for (int i = 0; i < out->vertex_count; i++)
    if (fabsf(dot(n, out->vertex[i]) - distance) < EPS * 3) {
      if (nc == POLY_FACE_VERTS)
        return false;
      memcpy(cap[nc++], out->vertex[i], 3 * sizeof(float));
    }
  if (nc < 3)
    return false;
  float center[3] = {0}, u[3] = {0}, v[3];
  for (int i = 0; i < nc; i++)
    for (int k = 0; k < 3; k++)
      center[k] += cap[i][k] / nc;
  u[fabsf(n[0]) < 0.8f ? 0 : 1] = 1;
  cross(n, u, v);
  unit(v);
  cross(v, n, u);
  float angle[POLY_FACE_VERTS];
  for (int i = 0; i < nc; i++) {
    float d[3];
    for (int k = 0; k < 3; k++)
      d[k] = cap[i][k] - center[k];
    angle[i] = atan2f(dot(d, v), dot(d, u));
  }
  for (int i = 1; i < nc; i++)
    for (int j = i; j > 0 && angle[j] < angle[j - 1]; j--) {
      float t = angle[j];
      angle[j] = angle[j - 1];
      angle[j - 1] = t;
      float q[3];
      memcpy(q, cap[j], sizeof q);
      memcpy(cap[j], cap[j - 1], sizeof q);
      memcpy(cap[j - 1], q, sizeof q);
    }
  if (!face_add(out, cap, nc, material, NULL))
    return false;
  return poly_validate(out);
}
bool poly_bevel(const LevelBrush *b, float radius, int segments, LevelConvex *out) {
  if (b->shape != LS_BOX || segments < 1 || segments > 4 || !isfinite(radius) || radius < 0.025f)
    return false;
  float c[3], inner[3];
  for (int k = 0; k < 3; k++) {
    c[k] = (b->min[k] + b->max[k]) * 0.5f;
    inner[k] = (b->max[k] - b->min[k]) * 0.5f - radius;
    if (inner[k] < 0.025f)
      return false;
  }
  LevelConvex *a = malloc(sizeof *a), *z = malloc(sizeof *z);
  if (!a || !z) {
    free(a);
    free(z);
    return false;
  }
  bool ok = poly_from_brush(b, a);
  /* Rounded-box support planes. Segments subdivide each quarter arc; spherical
   * corner planes close all three rounded edge families without open seams. */
  for (int x = 0; ok && x <= segments; x++)
    for (int y = 0; ok && y <= segments - x; y++) {
      int w = segments - x - y;
      if ((x == segments) || (y == segments) || (w == segments))
        continue;
      for (int sx = -1; ok && sx <= 1; sx += 2)
        for (int sy = -1; ok && sy <= 1; sy += 2)
          for (int sz = -1; ok && sz <= 1; sz += 2) {
            if ((!x && sx < 0) || (!y && sy < 0) || (!w && sz < 0))
              continue;
            float n[3] = {(float)(sx * x), (float)(sy * y), (float)(sz * w)};
            unit(n);
            float d =
                dot(n, c) + fabsf(n[0]) * inner[0] + fabsf(n[1]) * inner[1] + fabsf(n[2]) * inner[2] + radius;
            int axis = fabsf(n[0]) > fabsf(n[1]) ? 0 : 1;
            if (fabsf(n[2]) > fabsf(n[axis]))
              axis = 2;
            ok = poly_clip(a, n, d, b->tex[axis * 2 + (n[axis] < 0)], z);
            if (ok) {
              LevelConvex *t = a;
              a = z;
              z = t;
            }
          }
    }
  /* One segment is a chamfer rather than a no-op. */
  if (ok && segments == 1)
    for (int axis = 0; ok && axis < 3; axis++)
      for (int s = -1; ok && s <= 1; s += 2)
        for (int t = -1; ok && t <= 1; t += 2) {
          float n[3] = {0};
          n[(axis + 1) % 3] = (float)s;
          n[(axis + 2) % 3] = (float)t;
          unit(n);
          float d =
              dot(n, c) + fabsf(n[0]) * inner[0] + fabsf(n[1]) * inner[1] + fabsf(n[2]) * inner[2] + radius;
          ok = poly_clip(a, n, d, b->tex[axis * 2], z);
          if (ok) {
            LevelConvex *q = a;
            a = z;
            z = q;
          }
        }
  if (ok)
    *out = *a;
  free(a);
  free(z);
  return ok;
}
/* Incremental triangular hull followed by coplanar face merging. The input
 * numbering is preserved; moving a point into the solid is rejected, not lost.
 */
bool poly_hull(LevelConvex *p) {
  typedef struct {
    int a, b, c;
    float n[3], d;
  } Tri;
  Tri *tris = calloc(POLY_MAX_VERTS * 4, sizeof *tris);
  LevelConvex *old = malloc(sizeof *old);
  if (!tris || !old) {
    free(tris);
    free(old);
    return false;
  }
  *old = *p;
  int n = p->vertex_count, seed[4] = {0, -1, -1, -1}, nt = 0;
  float center[3] = {0};
  bool ok = false;
  if (n < 4 || n > POLY_MAX_VERTS)
    goto done;
  for (int i = 1; i < n; i++) {
    float d[3];
    for (int k = 0; k < 3; k++)
      d[k] = p->vertex[i][k] - p->vertex[0][k];
    if (dot(d, d) > EPS * EPS) {
      seed[1] = i;
      break;
    }
  }
  if (seed[1] < 0)
    goto done;
  float u[3], v[3], norm[3];
  for (int k = 0; k < 3; k++)
    u[k] = p->vertex[seed[1]][k] - p->vertex[0][k];
  for (int i = 1; i < n; i++) {
    for (int k = 0; k < 3; k++)
      v[k] = p->vertex[i][k] - p->vertex[0][k];
    cross(u, v, norm);
    if (unit(norm)) {
      seed[2] = i;
      break;
    }
  }
  if (seed[2] < 0)
    goto done;
  float plane = dot(norm, p->vertex[0]);
  for (int i = 1; i < n; i++)
    if (fabsf(dot(norm, p->vertex[i]) - plane) > EPS) {
      seed[3] = i;
      break;
    }
  if (seed[3] < 0)
    goto done;
  for (int i = 0; i < 4; i++)
    for (int k = 0; k < 3; k++)
      center[k] += p->vertex[seed[i]][k] * 0.25f;
  int initial[4][3] = {{0, 1, 2}, {0, 3, 1}, {0, 2, 3}, {1, 3, 2}};
  for (int stage = -4; stage < n; stage++) {
    int edges[POLY_MAX_VERTS * 12][2], ne = 0;
    if (stage < 0) {
      int *t = initial[stage + 4];
      edges[ne][0] = seed[t[0]];
      edges[ne++][1] = seed[t[1]];
    } else {
      bool is_seed = false;
      for (int i = 0; i < 4; i++)
        if (stage == seed[i])
          is_seed = true;
      if (is_seed)
        continue;
      int kept = 0;
      for (int j = 0; j < nt; j++)
        if (dot(tris[j].n, p->vertex[stage]) - tris[j].d > EPS) {
          int edge[3][2] = {{tris[j].a, tris[j].b}, {tris[j].b, tris[j].c}, {tris[j].c, tris[j].a}};
          for (int e = 0; e < 3; e++) {
            int found = -1;
            for (int h = 0; h < ne; h++)
              if (edges[h][0] == edge[e][1] && edges[h][1] == edge[e][0]) {
                found = h;
                break;
              }
            if (found >= 0) {
              edges[found][0] = edges[ne - 1][0];
              edges[found][1] = edges[--ne][1];
            } else {
              if (ne == POLY_MAX_VERTS * 12)
                goto done;
              edges[ne][0] = edge[e][0];
              edges[ne++][1] = edge[e][1];
            }
          }
        } else
          tris[kept++] = tris[j];
      nt = kept;
    }
    for (int e = 0; e < ne; e++) {
      if (nt == POLY_MAX_VERTS * 4)
        goto done;
      Tri *t = &tris[nt++];
      t->a = edges[e][0];
      t->b = edges[e][1];
      t->c = stage < 0 ? seed[initial[stage + 4][2]] : stage;
      for (int k = 0; k < 3; k++) {
        u[k] = p->vertex[t->b][k] - p->vertex[t->a][k];
        v[k] = p->vertex[t->c][k] - p->vertex[t->a][k];
      }
      cross(u, v, t->n);
      if (!unit(t->n))
        goto done;
      t->d = dot(t->n, p->vertex[t->a]);
      if (dot(t->n, center) > t->d) {
        int swap = t->b;
        t->b = t->c;
        t->c = swap;
        for (int k = 0; k < 3; k++)
          t->n[k] = -t->n[k];
        t->d = -t->d;
      }
    }
  }
  p->face_count = 0;
  bool used[POLY_MAX_VERTS * 4] = {0};
  for (int i = 0; i < nt; i++)
    if (!used[i]) {
      int edge[POLY_MAX_VERTS * 12][2], ne = 0;
      for (int j = i; j < nt; j++)
        if (!used[j] && dot(tris[i].n, tris[j].n) > 0.99999f && fabsf(tris[i].d - tris[j].d) < EPS * 4) {
          used[j] = true;
          int ee[3][2] = {{tris[j].a, tris[j].b}, {tris[j].b, tris[j].c}, {tris[j].c, tris[j].a}};
          for (int e = 0; e < 3; e++) {
            int found = -1;
            for (int h = 0; h < ne; h++)
              if (edge[h][0] == ee[e][1] && edge[h][1] == ee[e][0]) {
                found = h;
                break;
              }
            if (found >= 0) {
              edge[found][0] = edge[ne - 1][0];
              edge[found][1] = edge[--ne][1];
            } else {
              edge[ne][0] = ee[e][0];
              edge[ne++][1] = ee[e][1];
            }
          }
        }
      if (ne < 3 || ne > POLY_FACE_VERTS || p->face_count == POLY_MAX_FACES)
        goto done;
      PolyFace *f = &p->face[p->face_count++];
      memset(f, 0, sizeof *f);
      f->count = (uint16_t)ne;
      int at = edge[0][0];
      for (int j = 0; j < ne; j++) {
        f->index[j] = (uint16_t)at;
        int found = -1;
        for (int h = 0; h < ne; h++)
          if (edge[h][0] == at) {
            found = h;
            break;
          }
        if (found < 0)
          goto done;
        at = edge[found][1];
      }
      float best = -FLT_MAX;
      for (int j = 0; j < old->face_count; j++) {
        float nn[3], d;
        if (poly_plane(old, j, nn, &d)) {
          float score = dot(nn, tris[i].n);
          if (score > best) {
            best = score;
            f->material = old->face[j].material;
            f->uv = old->face[j].uv;
          }
        }
      }
    }
  ok = poly_validate(p);
done:
  if (!ok)
    *p = *old;
  free(old);
  free(tris);
  return ok;
}
bool poly_contains(const LevelConvex *p, const float x[3]) {
  for (int f = 0; f < p->face_count; f++) {
    float n[3], d;
    if (!poly_plane(p, f, n, &d) || dot(n, x) >= d - EPS)
      return false;
  }
  return true;
}
static bool separate(const LevelConvex *p, const float c[3], const float half[3], const float n[3]) {
  if (dot(n, n) < 1e-12f)
    return false;
  float mid = dot(n, c), r = fabsf(n[0]) * half[0] + fabsf(n[1]) * half[1] + fabsf(n[2]) * half[2],
        lo = FLT_MAX, hi = -FLT_MAX;
  for (int i = 0; i < p->vertex_count; i++) {
    float v = dot(n, p->vertex[i]);
    lo = fminf(lo, v);
    hi = fmaxf(hi, v);
    if (lo < mid + r - 1e-5f && hi > mid - r + 1e-5f)
      return false;
  }
  return hi <= mid - r + 1e-5f || lo >= mid + r - 1e-5f;
}
bool poly_overlap(const LevelConvex *p, const float feet[3], float radius, float tall) {
  float c[3] = {feet[0], feet[1] + tall * 0.5f, feet[2]}, h[3] = {radius, tall * 0.5f, radius};
  for (int k = 0; k < 3; k++) {
    float n[3] = {0};
    n[k] = 1;
    if (separate(p, c, h, n))
      return false;
  }
  for (int f = 0; f < p->face_count; f++) {
    const PolyFace *s = &p->face[f];
    float n[3], d;
    poly_plane(p, f, n, &d);
    if (dot(n, c) - (fabsf(n[0]) * h[0] + fabsf(n[1]) * h[1] + fabsf(n[2]) * h[2]) >= d - 1e-5f)
      return false;
    for (int j = 0; j < s->count; j++) {
      float e[3];
      for (int k = 0; k < 3; k++)
        e[k] = p->vertex[s->index[(j + 1) % s->count]][k] - p->vertex[s->index[j]][k];
      for (int k = 0; k < 3; k++) {
        float axis[3] = {0}, n2[3];
        axis[k] = 1;
        cross(e, axis, n2);
        if (separate(p, c, h, n2))
          return false;
      }
    }
  }
  return true;
}
bool poly_contact(const LevelConvex *p, const float feet[3], float radius, float tall, float normal[3],
                  float *penetration) {
  if (!poly_overlap(p, feet, radius, tall))
    return false;
  float c[3] = {feet[0], feet[1] + tall * 0.5f, feet[2]}, best = FLT_MAX;
  for (int f = 0; f < p->face_count; f++) {
    float n[3], d;
    if (!poly_plane(p, f, n, &d))
      return false;
    float depth = d - dot(n, c) + fabsf(n[0]) * radius + fabsf(n[1]) * tall * 0.5f + fabsf(n[2]) * radius;
    if (depth < best) {
      best = depth;
      memcpy(normal, n, sizeof n);
    }
  }
  if (penetration)
    *penetration = best;
  return true;
}
static int clip_rect(float in[][3], int count, float out[][3], int axis, float edge, bool upper) {
  int n = 0;
  for (int i = 0; i < count; i++) {
    float *a = in[i], *b = in[(i + 1) % count];
    bool ia = upper ? a[axis] <= edge : a[axis] >= edge, ib = upper ? b[axis] <= edge : b[axis] >= edge;
    if (ia)
      memcpy(out[n++], a, 3 * sizeof(float));
    if (ia != ib) {
      float t = (edge - a[axis]) / (b[axis] - a[axis]);
      for (int k = 0; k < 3; k++)
        out[n][k] = a[k] + (b[k] - a[k]) * t;
      /* Degenerate point/line footprints clip to both sides of the same
       * coordinate. Preserve that plane exactly, or roundoff can discard the
       * intersection on the immediately following clip (downhill floor probe).
       */
      out[n][axis] = edge;
      n++;
    }
  }
  return n;
}
float poly_top_max(const LevelConvex *p, float x0, float z0, float x1, float z1, float normal[3]) {
  float best = -FLT_MAX;
  for (int f = 0; f < p->face_count; f++) {
    float n[3], d;
    if (!poly_plane(p, f, n, &d) || n[1] < 1e-6f)
      continue;
    float a[POLY_FACE_VERTS + 8][3], b[POLY_FACE_VERTS + 8][3];
    const PolyFace *s = &p->face[f];
    for (int i = 0; i < s->count; i++)
      memcpy(a[i], p->vertex[s->index[i]], sizeof a[i]);
    int count = clip_rect(a, s->count, b, 0, x0, false);
    if (!count)
      continue;
    count = clip_rect(b, count, a, 0, x1, true);
    if (!count)
      continue;
    count = clip_rect(a, count, b, 2, z0, false);
    if (!count)
      continue;
    count = clip_rect(b, count, a, 2, z1, true);
    for (int i = 0; i < count; i++)
      if (a[i][1] > best) {
        best = a[i][1];
        if (normal)
          memcpy(normal, n, sizeof n);
      }
  }
  return best;
}
