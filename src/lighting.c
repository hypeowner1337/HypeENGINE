/* Sun + ambient fill/AO + static point lights. Exact triangle visibility with
 * a bounded median BVH; no distance stepping, AABB-only shadows or radiosity.
 * Luxel charts use the SAME triangles and vertex order as the XEX mesh. */
#include "lighting.h"
#include "world.h"
#include <float.h>
#include <stdarg.h>
#include <stdlib.h>

#ifndef PANELKA_RUNTIME_ONLY
static bool message(char *out, unsigned cap, const char *fmt, ...)
{
  if (cap) { va_list ap; va_start(ap, fmt); vsnprintf(out, cap, fmt, ap); va_end(ap); }
  return false;
}
#endif
const LevelEntity *lighting_sun(const Level *l)
{
  for (int i = 0; i < l->entity_count; i++) if (l->entities[i].type == LE_SUN) return &l->entities[i];
  return NULL;
}
bool lighting_aim(LevelEntity *e, const float p[3])
{
  if (!e || e->type != LE_SUN) return false;
  float d[3];
  for (int k = 0; k < 3; k++) { d[k] = p[k] - e->pos[k]; if (!isfinite(d[k])) return false; }
  if (norm3(d) < 0.01f) return false;
  memcpy(e->direction, d, sizeof d); return true;
}
/* FNV-1a over explicitly ordered scalar bytes: never struct padding, pointers,
 * endian-dependent memory, map names, selection, or editor visibility flags. */
static void hu(uint64_t *h, uint32_t u)
{
  for (int j = 0; j < 4; j++) { *h ^= (u >> (j * 8)) & 255u; *h *= UINT64_C(1099511628211); }
}
static void hf(uint64_t *h, float f)
{
  uint32_t u = 0; if (f != 0) memcpy(&u, &f, sizeof u); hu(h, u);
}
static void hv(uint64_t *h, const float *p, unsigned n) { for (unsigned i = 0; i < n; i++) hf(h, p[i]); }
static void huv(uint64_t *h, const LevelUV *u)
{
  hu(h, u->enabled);
  if (u->enabled) { hv(h, u->scale, 2); hv(h, u->offset, 2); hf(h, u->rotation); }
}
uint64_t lighting_signature(const Level *l)
{
  uint64_t h = UINT64_C(14695981039346656037);
  hu(&h, LIGHTMAP_ALGORITHM); hv(&h, l->ambient_color, 3); hf(&h, l->ambient_intensity); hf(&h, l->lightmap_scale);
  hu(&h, (uint32_t)l->brush_count);
  for (int i = 0; i < l->brush_count; i++) {
    const LevelBrush *b = &l->brushes[i];
    hu(&h, b->id); hv(&h, b->min, 3); hv(&h, b->max, 3); hv(&h, b->tint, 3);
    hu(&h, b->kind); hu(&h, b->solid); hu(&h, b->hidden); hu(&h, b->skip);
    hu(&h, b->fine); hu(&h, b->seed); hu(&h, b->shape);
    for (int j = 0; j < 6; j++) { hu(&h, b->tex[j]); huv(&h, &b->uv[j]); }
    const LevelDisplacement *d = level_displacement_const(l, b->id);
    if (d) {
      hu(&h, d->power); int n = (1 << d->power) + 1;
      for (int z = 0; z < n; z++) for (int x = 0; x < n; x++) hf(&h, d->height[z * LEVEL_DISP_STRIDE + x]);
    }
    const LevelConvex *p = level_convex_const(l, b->id);
    if (p) {
      hu(&h, (uint32_t)p->vertex_count); hu(&h, (uint32_t)p->face_count);
      for (int j = 0; j < p->vertex_count; j++) hv(&h, p->vertex[j], 3);
      for (int j = 0; j < p->face_count; j++) {
        const PolyFace *f = &p->face[j]; hu(&h, f->count); hu(&h, f->material); huv(&h, &f->uv);
        for (int k = 0; k < f->count; k++) hu(&h, f->index[k]);
      }
    }
  }
  for (int i = 0; i < l->entity_count; i++) {
    const LevelEntity *e = &l->entities[i];
    if (e->type == LE_SUN) {
      hu(&h, LE_SUN); hv(&h, e->direction, 3); hv(&h, e->color, 3); hf(&h, e->intensity);
    } else if (e->type == LE_LIGHT) {
      hu(&h, LE_LIGHT); hv(&h, e->pos, 3); hv(&h, e->color, 3); hf(&h, e->radius);
    }
  }
  hu(&h, (uint32_t)l->surface_count);
  for (int i = 0; i < l->surface_count; i++) {
    hu(&h, l->surfaces[i].direction);
    for (int j = 0; j < 4; j++) {
      const LevelVertex *v = &l->surfaces[i].v[j];
      hv(&h, v->pos, 3); hv(&h, v->color, 4); hv(&h, v->uv, 2); hv(&h, v->normal, 3);
    }
  }
  return h;
}
uint64_t lighting_mesh_signature(const LightMesh *m)
{
  /* Integer emission topology only. Float-bit mesh hashes would invalidate a
   * Windows bake on PPC because normal/sqrt rounding can differ by one ULP.
   * Exact authored geometry/UV/tint values are covered by input_signature. */
  uint64_t h = UINT64_C(14695981039346656037);
  hu(&h, m->quad_count); hu(&h, m->static_quads);
  for (uint32_t q = 0; q < m->quad_count; q++) {
    hu(&h, m->directions[q]); hu(&h, m->owners[q]);
  }
  return h;
}
bool lighting_current(const Level *l)
{
  return lighting_sun(l) && l->bake && l->bake->algorithm == LIGHTMAP_ALGORITHM &&
         l->bake->input_signature == lighting_signature(l);
}
const char *lighting_state(const Level *l)
{
  if (!lighting_sun(l)) return "LEGACY (no Sun)";
  if (!l->bake) return "NOT BAKED";
  return lighting_current(l) ? "BAKED / CURRENT" : "STALE / REBAKE REQUIRED";
}
static bool dimension(uint32_t n) { return n >= 16 && n <= LIGHTMAP_MAX_SIZE && !(n & (n - 1)); }
LevelBake *lighting_bake_create(uint32_t w, uint32_t h, uint32_t quads)
{
  if (!dimension(w) || !dimension(h) || !quads || quads > LIGHTMAP_MAX_QUADS) return NULL;
  LevelBake *b = calloc(1, sizeof *b); if (!b) return NULL;
  b->references = 1; b->algorithm = LIGHTMAP_ALGORITHM; b->width = w; b->height = h; b->quad_count = quads;
  b->charts = calloc(quads, sizeof *b->charts); b->pixels = calloc((size_t)w * h, sizeof *b->pixels);
  if (!b->charts || !b->pixels) { lighting_bake_release(b); return NULL; }
  for (uint32_t i = 0; i < w * h; i++) b->pixels[i] = 0xff000000u;
  return b;
}
LevelBake *lighting_bake_retain(LevelBake *b)
{
  if (b) __atomic_add_fetch(&b->references, 1, __ATOMIC_RELAXED);
  return b;
}
void lighting_bake_release(LevelBake *b)
{
  if (b && __atomic_sub_fetch(&b->references, 1, __ATOMIC_ACQ_REL) == 0) {
    free(b->charts); free(b->pixels); free(b);
  }
}
bool lighting_bake_valid(const LevelBake *b)
{
  if (!b) return true;
  if (b->algorithm != LIGHTMAP_ALGORITHM || !dimension(b->width) || !dimension(b->height) ||
      !b->quad_count || b->quad_count > LIGHTMAP_MAX_QUADS || !b->charts || !b->pixels ||
      b->written_charts != b->quad_count || b->written_pixels != b->width * b->height) return false;
  for (uint32_t i = 0; i < b->quad_count; i++) {
    const LightChart *c = &b->charts[i];
    if (!c->w && !c->h && !c->x && !c->y) continue;
    if (c->w < 4 || c->h < 4 || (uint32_t)c->x + c->w > b->width || (uint32_t)c->y + c->h > b->height) return false;
  }
  return true;
}
void lighting_chart_uv(const LevelBake *b, uint32_t q, int corner, float uv[2])
{
  uv[0] = uv[1] = 0;
  if (!b || q >= b->quad_count || !b->charts[q].w) return;
  const LightChart *c = &b->charts[q];
  uv[0] = (c->x + (corner == 1 || corner == 2 ? c->w - 1.5f : 1.5f)) / b->width;
  uv[1] = (c->y + (corner >= 2 ? c->h - 1.5f : 1.5f)) / b->height;
}
void lighting_sample(const LevelBake *b, float u, float v, float out[3])
{
  out[0] = out[1] = out[2] = 1;
  if (!b || u <= 0 || v <= 0) return;
  float x = clampf(u * b->width - 0.5f, 0, (float)b->width - 1), y = clampf(v * b->height - 0.5f, 0, (float)b->height - 1);
  unsigned x0 = (unsigned)x, y0 = (unsigned)y, x1 = x0 + 1 < b->width ? x0 + 1 : x0, y1 = y0 + 1 < b->height ? y0 + 1 : y0;
  uint32_t p[4] = { b->pixels[y0 * b->width + x0], b->pixels[y0 * b->width + x1],
                    b->pixels[y1 * b->width + x0], b->pixels[y1 * b->width + x1] };
  for (int k = 0; k < 3; k++) {
    int shift = 16 - k * 8;
    float a = (float)((p[0] >> shift) & 255), c = (float)((p[1] >> shift) & 255);
    float d = (float)((p[2] >> shift) & 255), e = (float)((p[3] >> shift) & 255);
    out[k] = lerpf(lerpf(a, c, x - x0), lerpf(d, e, x - x0), y - y0) * (LIGHTMAP_RANGE / 255.0f);
  }
}
void lighting_unshadowed(const Level *l, const float p[3], const float n[3], float out[3])
{
  const LevelEntity *sun = lighting_sun(l);
  float cosine = sun ? fmaxf(0, -dot3(n, sun->direction)) * sun->intensity : 0;
  for (int k = 0; k < 3; k++) out[k] = l->ambient_color[k] * l->ambient_intensity + (sun ? sun->color[k] * cosine : 0);
  for (int i = 0; i < l->entity_count; i++) {
    const LevelEntity *e = &l->entities[i]; if (e->type != LE_LIGHT) continue;
    float d[3]; for (int k = 0; k < 3; k++) d[k] = e->pos[k] - p[k];
    float len = norm3(d); if (len >= e->radius) continue;
    float fall = 1 - len / e->radius, face = fmaxf(0, dot3(n, d));
    for (int k = 0; k < 3; k++) out[k] += e->color[k] * fall * fall * face * 1.6f;
  }
}

#ifndef PANELKA_RUNTIME_ONLY
typedef struct { float p[3][3], lo[3], hi[3], center[3]; uint32_t id; } Triangle;
typedef struct { float lo[3], hi[3]; uint32_t first, count, left, right; } Node;
typedef struct {
  Triangle *triangles;
  Node *nodes;
  uint32_t triangles_count, nodes_count, work;
  LightingProgress progress; void *context; bool cancelled;
} Scene;
static bool progress(Scene *s, const char *phase, uint32_t done, uint32_t total)
{
  if (s->cancelled) return false;
  if (s->progress && !s->progress(s->context, phase, done, total)) s->cancelled = true;
  return !s->cancelled;
}
static bool triangle_before(const Triangle *a, const Triangle *b, int axis)
{
  return a->center[axis] < b->center[axis] || (a->center[axis] == b->center[axis] && a->id < b->id);
}
static void median(Triangle *t, uint32_t lo, uint32_t hi, uint32_t mid, int axis)
{
  while (lo < hi) {
    Triangle pivot = t[lo + (hi - lo) / 2];
    uint32_t i = lo, j = hi;
    for (;;) {
      while (triangle_before(&t[i], &pivot, axis)) i++;
      while (triangle_before(&pivot, &t[j], axis)) j--;
      if (i >= j) break;
      Triangle a = t[i]; t[i] = t[j]; t[j] = a; i++; j--;
    }
    if (mid <= j) hi = j; else lo = j + 1;
  }
}
static uint32_t build_node(Scene *s, uint32_t first, uint32_t count)
{
  uint32_t index = s->nodes_count++; Node *n = &s->nodes[index]; n->first = first; n->count = count;
  float clo[3] = { FLT_MAX, FLT_MAX, FLT_MAX }, chi[3] = { -FLT_MAX, -FLT_MAX, -FLT_MAX };
  for (int k = 0; k < 3; k++) { n->lo[k] = FLT_MAX; n->hi[k] = -FLT_MAX; }
  for (uint32_t i = first; i < first + count; i++) for (int k = 0; k < 3; k++) {
    const Triangle *t = &s->triangles[i];
    n->lo[k] = fminf(n->lo[k], t->lo[k]); n->hi[k] = fmaxf(n->hi[k], t->hi[k]);
    clo[k] = fminf(clo[k], t->center[k]); chi[k] = fmaxf(chi[k], t->center[k]);
  }
  if (count <= 8 || s->cancelled) return index;
  int axis = 0; if (chi[1] - clo[1] > chi[axis] - clo[axis]) axis = 1;
  if (chi[2] - clo[2] > chi[axis] - clo[axis]) axis = 2;
  uint32_t half = count / 2;
  median(s->triangles, first, first + count - 1, first + half, axis);
  s->work += count;
  if (!progress(s, "BVH", s->nodes_count, s->triangles_count * 2)) return index;
  n->left = build_node(s, first, half); n->right = build_node(s, first + half, count - half); n->count = 0;
  return index;
}
static bool ray_box(const float p[3], const float d[3], const float lo[3], const float hi[3], float limit)
{
  float near = 0.00001f, far = limit;
  for (int k = 0; k < 3; k++) {
    if (fabsf(d[k]) < 1e-12f) { if (p[k] < lo[k] - 1e-5f || p[k] > hi[k] + 1e-5f) return false; }
    else {
      float a = (lo[k] - p[k]) / d[k], b = (hi[k] - p[k]) / d[k];
      if (a > b) { float swap = a; a = b; b = swap; }
      near = fmaxf(near, a); far = fminf(far, b); if (far < near) return false;
    }
  }
  return true;
}
static bool ray_triangle(const Triangle *t, const float p[3], const float d[3], float limit)
{
  float e1[3], e2[3], h[3], a[3], q[3];
  for (int k = 0; k < 3; k++) { e1[k] = t->p[1][k] - t->p[0][k]; e2[k] = t->p[2][k] - t->p[0][k]; a[k] = p[k] - t->p[0][k]; }
  cross3(d, e2, h); float det = dot3(e1, h); if (fabsf(det) < 1e-9f) return false;
  float inverse = 1 / det, u = dot3(a, h) * inverse; if (u < -1e-6f || u > 1.000001f) return false;
  cross3(a, e1, q); float v = dot3(d, q) * inverse; if (v < -1e-6f || u + v > 1.000001f) return false;
  float distance = dot3(e2, q) * inverse; return distance > 0.0001f && distance < limit;
}
static bool occluded(const Scene *s, const float p[3], const float d[3], float limit)
{
  if (!s->triangles_count) return false;
  uint32_t stack[64], used = 1; stack[0] = 0;
  while (used) {
    const Node *n = &s->nodes[stack[--used]];
    if (!ray_box(p, d, n->lo, n->hi, limit)) continue;
    if (!n->count) { stack[used++] = n->left; stack[used++] = n->right; }
    else for (uint32_t i = n->first; i < n->first + n->count; i++)
      if (ray_triangle(&s->triangles[i], p, d, limit)) return true;
  }
  return false;
}
static bool scene_build(Scene *s, const LightMesh *m)
{
  s->triangles = malloc((size_t)m->static_quads * 2 * sizeof *s->triangles);
  s->nodes = calloc((size_t)m->static_quads * 4 + 1, sizeof *s->nodes);
  if ((!s->triangles && m->static_quads) || !s->nodes) return false;
  static const int corner[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } };
  for (uint32_t q = 0; q < m->static_quads; q++) {
    if ((q & 127u) == 0 && !progress(s, "Triangles", q, m->static_quads)) return false;
    if (m->directions[q] == 7 || dot3(m->vertices[q * 4].normal, m->vertices[q * 4].normal) < 0.5f ||
        dot3(m->vertices[q * 4].normal, m->vertices[q * 4].normal) > 1.5f) continue;
    for (int j = 0; j < 2; j++) {
      Triangle t = { .id = q * 2 + (unsigned)j }; float e1[3], e2[3], normal[3];
      for (int k = 0; k < 3; k++) {
        for (int v = 0; v < 3; v++) t.p[v][k] = m->vertices[q * 4 + (unsigned)corner[j][v]].pos[k];
        e1[k] = t.p[1][k] - t.p[0][k]; e2[k] = t.p[2][k] - t.p[0][k];
        t.lo[k] = fminf(t.p[0][k], fminf(t.p[1][k], t.p[2][k]));
        t.hi[k] = fmaxf(t.p[0][k], fmaxf(t.p[1][k], t.p[2][k]));
        t.center[k] = (t.lo[k] + t.hi[k]) * 0.5f;
      }
      cross3(e1, e2, normal); if (dot3(normal, normal) < 1e-12f) continue;
      s->triangles[s->triangles_count++] = t;
    }
  }
  if (s->triangles_count) build_node(s, 0, s->triangles_count);
  return !s->cancelled;
}

typedef struct { uint32_t quad; uint16_t w, h; } Packing;
static int packing_order(const void *a, const void *b)
{
  const Packing *x = a, *y = b;
  if (x->h != y->h) return x->h > y->h ? -1 : 1;
  if (x->w != y->w) return x->w > y->w ? -1 : 1;
  return x->quad < y->quad ? -1 : x->quad > y->quad;
}
static float edge(const float a[3], const float b[3])
{
  float d[3]; for (int k = 0; k < 3; k++) d[k] = a[k] - b[k]; return sqrtf(dot3(d, d));
}
static unsigned power2(unsigned x) { unsigned n = 16; while (n < x && n <= LIGHTMAP_MAX_SIZE) n *= 2; return n; }
static LevelBake *pack(const LightMesh *m, float scale)
{
  Packing *p = malloc((size_t)m->quad_count * sizeof *p); if (!p) return NULL;
  unsigned count = 0;
  for (uint32_t q = 0; q < m->quad_count; q++) {
    const GameVertex *v = &m->vertices[q * 4]; float length = dot3(v[0].normal, v[0].normal);
    if (m->directions[q] == 7 || length < 0.5f || length > 1.5f) continue;
    float u = fmaxf(edge(v[0].pos, v[1].pos), edge(v[3].pos, v[2].pos));
    float t = fmaxf(edge(v[0].pos, v[3].pos), edge(v[1].pos, v[2].pos));
    float w = fmaxf(2, ceilf(u / scale) + 1) + 2, h = fmaxf(2, ceilf(t / scale) + 1) + 2;
    if (w > LIGHTMAP_MAX_SIZE || h > LIGHTMAP_MAX_SIZE) { free(p); return NULL; }
    p[count++] = (Packing){ q, (uint16_t)w, (uint16_t)h };
  }
  qsort(p, count, sizeof *p, packing_order);
  unsigned best_w = 0, best_h = 0, best_area = UINT32_MAX;
  for (unsigned w = 16; w <= LIGHTMAP_MAX_SIZE; w *= 2) {
    unsigned x = 0, y = 0, row = 0; bool ok = true;
    for (unsigned i = 0; i < count; i++) {
      if (p[i].w > w) { ok = false; break; }
      if (x + p[i].w > w) { x = 0; y += row; row = 0; }
      x += p[i].w; if (p[i].h > row) row = p[i].h;
      if (y + row > LIGHTMAP_MAX_SIZE) { ok = false; break; }
    }
    unsigned h = power2(y + row);
    if (ok && h <= LIGHTMAP_MAX_SIZE && w * h < best_area) { best_w = w; best_h = h; best_area = w * h; }
  }
  LevelBake *b = best_w ? lighting_bake_create(best_w, best_h, m->quad_count) : NULL;
  if (b) {
    unsigned x = 0, y = 0, row = 0;
    for (unsigned i = 0; i < count; i++) {
      if (x + p[i].w > best_w) { x = 0; y += row; row = 0; }
      b->charts[p[i].quad] = (LightChart){ (uint16_t)x, (uint16_t)y, p[i].w, p[i].h };
      x += p[i].w; if (p[i].h > row) row = p[i].h;
    }
  }
  free(p); return b;
}
/* Piecewise barycentric interpolation, NOT bilinear geometry: matches the
 * GPU's (0,1,2),(0,2,3), including triangular/warped heightfield quads. */
static void surface_point(const GameVertex *v, float u, float t, float p[3], float n[3])
{
  u = clampf(u, 0.0001f, 0.9999f); t = clampf(t, 0.0001f, 0.9999f);
  float w[4] = { 1 - fmaxf(u, t), fmaxf(0, u - t), fminf(u, t), fmaxf(0, t - u) };
  for (int k = 0; k < 3; k++) {
    p[k] = n[k] = 0;
    for (int j = 0; j < 4; j++) { p[k] += v[j].pos[k] * w[j]; n[k] += v[j].normal[k] * w[j]; }
  }
  norm3(n); for (int k = 0; k < 3; k++) p[k] += n[k] * 0.006f;
}
static float ambient_visibility(const Scene *s, const float p[3], const float n[3])
{
  float t[3] = { 0, 1, 0 }, a[3], b[3]; if (fabsf(n[1]) > 0.9f) { t[0] = 1; t[1] = 0; }
  cross3(n, t, a); norm3(a); cross3(n, a, b);
  /* Cosine-weighted fixed hemisphere; local AO only, 3 metres, not fake GI. */
  static const float sample[6][3] = { { .35f, 0, .937f }, { -.45f, .25f, .857f }, { .15f, -.60f, .786f },
                                     { .65f, .45f, .612f }, { -.65f, -.45f, .612f }, { -.15f, .85f, .505f } };
  float open = 0;
  for (int i = 0; i < 6; i++) {
    float ray[3]; for (int k = 0; k < 3; k++) ray[k] = a[k] * sample[i][0] + b[k] * sample[i][1] + n[k] * sample[i][2];
    norm3(ray); if (!occluded(s, p, ray, 3.0f)) open += 1.0f / 6;
  }
  return 0.35f + 0.65f * open;
}
static void luxel(const Level *l, const Scene *s, const LevelEntity *sun, const GameVertex *v,
                  float u, float t, float du, float dv, float out[3])
{
  float p[3], n[3]; surface_point(v, u, t, p, n);
  float ambient = ambient_visibility(s, p, n);
  for (int k = 0; k < 3; k++) out[k] = l->ambient_color[k] * l->ambient_intensity * ambient;
  if (sun->intensity > 0) {
    float ray[3] = { -sun->direction[0], -sun->direction[1], -sun->direction[2] }, direct = 0;
    static const float offset[4][2] = { { -.25f, -.25f }, { .25f, -.25f }, { -.25f, .25f }, { .25f, .25f } };
    for (int j = 0; j < 4; j++) {
      float q[3], normal[3]; surface_point(v, u + offset[j][0] * du, t + offset[j][1] * dv, q, normal);
      float cosine = fmaxf(0, dot3(normal, ray));
      if (cosine > 0 && !occluded(s, q, ray, 40000.0f)) direct += cosine * 0.25f * sun->intensity;
    }
    for (int k = 0; k < 3; k++) out[k] += sun->color[k] * direct;
  }
  for (int i = 0; i < l->entity_count; i++) {
    const LevelEntity *e = &l->entities[i]; if (e->type != LE_LIGHT) continue;
    float ray[3]; for (int k = 0; k < 3; k++) ray[k] = e->pos[k] - p[k];
    float length = norm3(ray); if (length >= e->radius || length < .0001f) continue;
    float face = fmaxf(0, dot3(n, ray)); if (face <= 0 || occluded(s, p, ray, fmaxf(0, length - 0.01f))) continue;
    float fall = 1 - length / e->radius;
    for (int k = 0; k < 3; k++) out[k] += e->color[k] * face * fall * fall * 1.6f;
  }
}
bool lighting_bake(const Level *l, LevelBake **out, LightingProgress callback, void *context,
                   char *msg, unsigned cap)
{
  if (!out) return message(msg, cap, "Missing bake output");
  *out = NULL; LevelError error;
  if (!level_validate(l, &error)) return message(msg, cap, "%s", error.message);
  const LevelEntity *sun = lighting_sun(l);
  if (!sun) return message(msg, cap, "Add one Sun entity before baking");
  Scene scene = { .progress = callback, .context = context };
  if (!progress(&scene, "Mesh", 0, 1)) return message(msg, cap, "Bake cancelled; old bake kept");
  if (!world_build_level_unlit(l)) return message(msg, cap, "Engine mesh/range/train budget exceeded; old bake kept");
  LightMesh mesh; world_light_mesh(&mesh);
  if (!mesh.quad_count) return message(msg, cap, "No visible geometry to bake");
  LevelBake *b = pack(&mesh, l->lightmap_scale);
  if (!b) return message(msg, cap, "Lightmap exceeds 2048x2048 / memory budget. Increase metres per luxel; old bake kept");
  b->input_signature = lighting_signature(l); b->mesh_signature = lighting_mesh_signature(&mesh);
  if (!scene_build(&scene, &mesh)) {
    free(scene.triangles); free(scene.nodes); lighting_bake_release(b);
    return message(msg, cap, scene.cancelled ? "Bake cancelled; old bake kept" : "Not enough memory for shadow BVH; old bake kept");
  }
  uint32_t total = 0, done = 0;
  for (uint32_t q = 0; q < b->quad_count; q++) total += (uint32_t)b->charts[q].w * b->charts[q].h;
  for (uint32_t q = 0; q < b->quad_count && !scene.cancelled; q++) {
    const LightChart *c = &b->charts[q]; if (!c->w) continue;
    float du = 1.0f / (c->w - 3), dv = 1.0f / (c->h - 3);
    for (unsigned y = 1; y + 1 < c->h && !scene.cancelled; y++) {
      if (!progress(&scene, "Luxels", done, total)) break;
      for (unsigned x = 1; x + 1 < c->w; x++) {
        if (!(x & 31u) && !progress(&scene, "Luxels", done, total)) break;
        float light[3]; luxel(l, &scene, sun, mesh.vertices + q * 4, (x - 1) * du, (y - 1) * dv, du, dv, light);
        uint32_t pixel = 0xff000000u;
        for (int k = 0; k < 3; k++) pixel |= (uint32_t)floorf(clampf(light[k] / LIGHTMAP_RANGE, 0, 1) * 255 + .5f) << (16 - 8 * k);
        b->pixels[(c->y + y) * b->width + c->x + x] = pixel; done++;
      }
    }
    /* Edge dilation: bilinear filtering never samples a neighbouring chart. */
    for (unsigned y = 1; y + 1 < c->h; y++) {
      uint32_t row = (c->y + y) * b->width + c->x;
      b->pixels[row] = b->pixels[row + 1]; b->pixels[row + c->w - 1] = b->pixels[row + c->w - 2]; done += 2;
    }
    memcpy(b->pixels + c->y * b->width + c->x, b->pixels + (c->y + 1) * b->width + c->x, c->w * sizeof(uint32_t));
    memcpy(b->pixels + (c->y + c->h - 1) * b->width + c->x, b->pixels + (c->y + c->h - 2) * b->width + c->x, c->w * sizeof(uint32_t));
    done += c->w * 2;
  }
  free(scene.triangles); free(scene.nodes);
  if (scene.cancelled || !progress(&scene, "Complete", total, total)) {
    lighting_bake_release(b); return message(msg, cap, "Bake cancelled; old bake kept");
  }
  b->written_charts = b->quad_count; b->written_pixels = b->width * b->height;
  *out = b;
  if (cap) snprintf(msg, cap, "Baked %u quads, %ux%u lightmap, %.2f MiB; Sun + shadowed lamps + ambient/AO",
                     b->quad_count, b->width, b->height, (double)(b->width * b->height * 4u) / 1048576.0);
  return true;
}

#endif /* offline baker; never executed/linked into the runtime-only XEX */
