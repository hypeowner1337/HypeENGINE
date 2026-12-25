// The world as an engine sees it: collision boxes in a grid, light baked into
// vertices once at start-up, one static mesh cut into cells, and the queries
// the game needs. What stands where is in map.c.
#include "world.h"

#include <stdlib.h>

const float N_RAW[3] = { 0.0f, 0.0f, 0.0f };
const float N_SHADE[3] = { 0.0f, -2.0f, 0.0f };
const float N_DECAL[3] = { 0.0f, 3.0f, 0.0f };
const float N_GLOW[3] = { 0.0f, 5.0f, 0.0f };

#define MAX_BOXES 4096
Box boxes[MAX_BOXES];
int box_count;
int growth_steps;
float train_offset;

Lamp lamps[128];
int lamp_count;

// ---------------------------------------------------------------------------
// Quads
// ---------------------------------------------------------------------------
void quad_add(Quads *q, const float corner[4][3], const float normal[4][3], const float uv[4][2],
              const float color[4][4])
{
  if (q->vert_count + 4 > q->vert_max) {
    q->full = true;
    return;
  }
  uint32_t base = q->vert_count;
  for (int i = 0; i < 4; i++) {
    GameVertex *v = &q->verts[base + (uint32_t)i];
    memcpy(v->pos, corner[i], sizeof v->pos);
    memcpy(v->color, color[i], sizeof v->color);
    memcpy(v->uv, uv[i], sizeof v->uv);
    memcpy(v->normal, normal[i], sizeof v->normal);
    v->light_uv[0] = v->light_uv[1] = 0;
  }
  q->vert_count += 4;
  uint32_t *ix = &q->indices[q->index_count];
  ix[0] = base;
  ix[1] = base + 1;
  ix[2] = base + 2;
  ix[3] = base;
  ix[4] = base + 2;
  ix[5] = base + 3;
  q->index_count += 6;
}

// Atlas UV at fraction (fu, fv) of a tile, fv growing UP the picture. Half a
// texel stays clear of the neighbours.
static void tile_uv(int tex, float fu, float fv, float out[2])
{
  int x, y, w, h;
  atlas_rect(tex, &x, &y, &w, &h);
  out[0] = ((float)x + 0.5f + clampf(fu, 0.0f, 1.0f) * ((float)w - 1.0f)) / GAME_ATLAS_SIZE;
  out[1] = ((float)y + 0.5f + (1.0f - clampf(fv, 0.0f, 1.0f)) * ((float)h - 1.0f)) / GAME_ATLAS_SIZE;
}

static void quad_part(Quads *q, const float corner[4][3], const float normal[4][3], int tex, const float part[4],
                      const float color[4])
{
  float uv[4][2], col[4][4];
  tile_uv(tex, part[0], part[1], uv[0]);
  tile_uv(tex, part[2], part[1], uv[1]);
  tile_uv(tex, part[2], part[3], uv[2]);
  tile_uv(tex, part[0], part[3], uv[3]);
  for (int i = 0; i < 4; i++)
    memcpy(col[i], color, sizeof col[i]);
  quad_add(q, corner, normal, uv, col);
}

void quad_flat(Quads *q, const float corner[4][3], const float normal[3], int tex, const float color[4])
{
  static const float whole[4] = { 0, 0, 1, 1 };
  float n[4][3];
  for (int i = 0; i < 4; i++)
    memcpy(n[i], normal, sizeof n[i]);
  quad_part(q, corner, n, tex, whole, color);
}

// ---------------------------------------------------------------------------
// The static mesh. Quads are collected first, lit, then their indices are
// sorted by cell and by the way they face.
// ---------------------------------------------------------------------------
#define MAX_QUADS GAME_WORLD_MAX_QUADS
static GameVertex mesh_verts[MAX_QUADS * 4];
static uint32_t mesh_indices[MAX_QUADS * 6]; // while collecting: quad order; then sorted
static uint32_t sort_buffer[MAX_QUADS * 6];
static Quads mesh = { mesh_verts, mesh_indices, 0, 0, MAX_QUADS * 4, false };
enum { DIR_ANY = 6, DIR_DECAL = 7, DIRS = 8 };
static uint8_t quad_dir[MAX_QUADS];
static uint32_t quad_owner[MAX_QUADS], emission_owner, static_quads;
static LevelBake *applied_bake;
static bool sunlight;
static LevelEntity active_sun;
static float active_ambient[3], active_ambient_intensity;

#define CELL_M 24.0f
#define CELLS_X 12
#define CELLS_Y 5
#define CELLS_Z 13
#define CELLS (CELLS_X * CELLS_Y * CELLS_Z)
static const float cell_origin[3] = { -108.0f, -40.0f, -220.0f };
typedef struct {
  float lo[3], hi[3];
  uint32_t first[DIRS + 1];
} Cell;
static Cell cells[CELLS];

static void mark_quads(uint32_t from, int dir)
{
  for (uint32_t i = from / 4; i < mesh.vert_count / 4; i++) {
    quad_dir[i] = (uint8_t)dir; quad_owner[i] = emission_owner;
  }
}

// ---------------------------------------------------------------------------
// Building tools
// ---------------------------------------------------------------------------
Box *bx(float x0, float y0, float z0, float x1, float y1, float z1, int tex)
{
  Box *b = &boxes[box_count < MAX_BOXES ? box_count++ : MAX_BOXES - 1];
  memset(b, 0, sizeof *b);
  b->min[0] = fminf(x0, x1);
  b->min[1] = fminf(y0, y1);
  b->min[2] = fminf(z0, z1);
  b->max[0] = fmaxf(x0, x1);
  b->max[1] = fmaxf(y0, y1);
  b->max[2] = fmaxf(z0, z1);
  for (int i = 0; i < 6; i++)
    b->tex[i] = (uint16_t)tex;
  tint(b, 1, 1, 1);
  b->solid = true;
  b->fine = 1;
  b->seed = (uint8_t)box_count;
  return b;
}

Box *deco(float x0, float y0, float z0, float x1, float y1, float z1, int tex, const float t[3])
{
  Box *b = bx(x0, y0, z0, x1, y1, z1, tex);
  b->solid = false;
  tint(b, t[0], t[1], t[2]);
  return b;
}

void block(float x0, float y0, float z0, float x1, float y1, float z1)
{
  bx(x0, y0, z0, x1, y1, z1, T_BLACK)->hidden = true;
}

void faces(Box *b, int side, int top, int bottom)
{
  b->tex[F_PX] = b->tex[F_NX] = b->tex[F_PZ] = b->tex[F_NZ] = (uint16_t)side;
  b->tex[F_PY] = (uint16_t)top;
  b->tex[F_NY] = (uint16_t)bottom;
}

void tint(Box *b, float r, float g, float bl)
{
  b->tint[0] = r;
  b->tint[1] = g;
  b->tint[2] = bl;
}

typedef struct {
  int corner[4]; // bit 0 x+, bit 1 y+, bit 2 z+; (u0,v0) (u1,v0) (u1,v1) (u0,v1)
  int n_axis;
  float n_sign;
  int u_axis;
  float u_sign;
  int v_axis;
  float v_sign;
} FaceDef;

static const FaceDef face_defs[6] = {
  { { 5, 1, 3, 7 }, 0, 1.0f, 2, -1.0f, 1, 1.0f },  // +X
  { { 0, 4, 6, 2 }, 0, -1.0f, 2, 1.0f, 1, 1.0f },  // -X
  { { 6, 7, 3, 2 }, 1, 1.0f, 0, 1.0f, 2, -1.0f },  // +Y
  { { 0, 1, 5, 4 }, 1, -1.0f, 0, 1.0f, 2, 1.0f },  // -Y
  { { 4, 5, 7, 6 }, 2, 1.0f, 0, 1.0f, 1, 1.0f },   // +Z
  { { 1, 0, 2, 3 }, 2, -1.0f, 0, -1.0f, 1, 1.0f }, // -Z
};

#define TILE_M 3.0f // one atlas tile = one 3 m wall panel = one floor

void hexa(const float c[8][3], const int tex[6], const float t[3], bool stretch)
{
  uint32_t from = mesh.vert_count;
  for (int f = 0; f < 6; f++) {
    float quad[4][3], n[4][3], du[3], dv[3];
    for (int i = 0; i < 4; i++)
      memcpy(quad[i], c[face_defs[f].corner[i]], sizeof quad[i]);
    for (int k = 0; k < 3; k++) {
      du[k] = quad[1][k] - quad[0][k] + quad[2][k] - quad[3][k];
      dv[k] = quad[3][k] - quad[0][k] + quad[2][k] - quad[1][k];
    }
    cross3(du, dv, n[0]);
    if (norm3(n[0]) < 1e-5f)
      continue; // collapsed side of a wedge
    for (int i = 1; i < 4; i++)
      memcpy(n[i], n[0], sizeof n[i]);
    float part[4] = { 0, 0, 1, 1 }, col[4] = { t[0], t[1], t[2], 1 };
    float lu = sqrtf(dot3(du, du)) * 0.5f / TILE_M, lv = sqrtf(dot3(dv, dv)) * 0.5f / TILE_M;
    if (!stretch) {
      part[2] = fminf(lu, 1.0f);
      part[3] = fminf(lv, 1.0f);
      quad_part(&mesh, quad, n, tex[f], part, col);
      continue;
    }
    int nu = lu > 1.5f ? (int)(lu + 0.5f) : 1, nv = lv > 1.5f ? (int)(lv + 0.5f) : 1;
    for (int j = 0; j < nv; j++)
      for (int i = 0; i < nu; i++) {
        float piece[4][3];
        for (int c4 = 0; c4 < 4; c4++) {
          float a = (float)(i + (c4 == 1 || c4 == 2)) / (float)nu, b = (float)(j + (c4 >= 2)) / (float)nv;
          for (int k = 0; k < 3; k++)
            piece[c4][k] = lerpf(lerpf(quad[0][k], quad[1][k], a), lerpf(quad[3][k], quad[2][k], a), b);
        }
        quad_part(&mesh, piece, n, tex[f], part, col);
      }
  }
  mark_quads(from, DIR_ANY);
}

static void box_corners(const float c[3], const float ax[3], const float ay[3], const float az[3], float out[8][3])
{
  for (int i = 0; i < 8; i++)
    for (int k = 0; k < 3; k++)
      out[i][k] = c[k] + ax[k] * (i & 1 ? 1.0f : -1.0f) + ay[k] * (i & 2 ? 1.0f : -1.0f) + az[k] * (i & 4 ? 1.0f : -1.0f);
}

void turned(const float c[3], float yaw, float tilt, const float half[3], int tex, const float t[3])
{
  float cy = cosf(yaw), sy = sinf(yaw), ct = cosf(tilt), st = sinf(tilt);
  float ax[3] = { cy * half[0], 0, sy * half[0] };
  float az[3] = { -sy * ct * half[2], st * half[2], cy * ct * half[2] };
  float ay[3] = { sy * st * half[1], ct * half[1], -cy * st * half[1] };
  float corner[8][3];
  box_corners(c, ax, ay, az, corner);
  hexa(corner, (const int[6]){ tex, tex, tex, tex, tex, tex }, t, false);
}

// Two unit vectors square to dir; b is as close to straight up as it can be.
static void frame_of(const float dir[3], float a[3], float b[3])
{
  float up[3] = { 0, 1, 0 };
  if (fabsf(dir[1]) > 0.98f)
    up[1] = 0, up[2] = 1;
  cross3(dir, up, a);
  norm3(a);
  cross3(a, dir, b);
}

void beam(const float a[3], const float b[3], float w, float h, int tex, const float t[3])
{
  float dir[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, side[3], up[3];
  float len = norm3(dir);
  frame_of(dir, side, up);
  int n = (int)ceilf(len / TILE_M);
  for (int i = 0; i < n; i++) {
    float t0 = len * (float)i / (float)n, t1 = len * (float)(i + 1) / (float)n, c[3], ax[3], ay[3], az[3];
    for (int k = 0; k < 3; k++) {
      c[k] = a[k] + dir[k] * (t0 + t1) * 0.5f;
      ax[k] = dir[k] * (t1 - t0) * 0.5f;
      ay[k] = up[k] * h * 0.5f;
      az[k] = side[k] * w * 0.5f;
    }
    float corner[8][3];
    box_corners(c, ax, ay, az, corner);
    hexa(corner, (const int[6]){ tex, tex, tex, tex, tex, tex }, t, false);
  }
}

void tube(const float a[3], const float b[3], float r0, float r1, int sides, int tex, const float t[3], bool caps)
{
  uint32_t from = mesh.vert_count;
  float dir[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, u[3], v[3];
  float len = norm3(dir), col[4] = { t[0], t[1], t[2], 1 };
  frame_of(dir, u, v);
  int n = (int)ceilf(len / TILE_M);
  float ring[17][3];
  for (int i = 0; i <= sides; i++) {
    float ang = 6.2831853f * (float)i / (float)sides;
    for (int k = 0; k < 3; k++)
      ring[i][k] = u[k] * cosf(ang) + v[k] * sinf(ang);
  }
  for (int s = 0; s < n; s++) {
    float t0 = (float)s / (float)n, t1 = (float)(s + 1) / (float)n;
    float ra = lerpf(r0, r1, t0), rb = lerpf(r0, r1, t1), v1 = fminf(len / (float)n / TILE_M, 1.0f);
    for (int i = 0; i < sides; i++) {
      float quad[4][3], nn[4][3];
      for (int k = 0; k < 3; k++) {
        quad[0][k] = a[k] + dir[k] * len * t0 + ring[i][k] * ra;
        quad[1][k] = a[k] + dir[k] * len * t0 + ring[i + 1][k] * ra;
        quad[2][k] = a[k] + dir[k] * len * t1 + ring[i + 1][k] * rb;
        quad[3][k] = a[k] + dir[k] * len * t1 + ring[i][k] * rb;
        nn[0][k] = nn[3][k] = ring[i][k];
        nn[1][k] = nn[2][k] = ring[i + 1][k];
      }
      float part[4] = { (float)(i % 4) * 0.25f, 0, (float)(i % 4 + 1) * 0.25f, v1 };
      quad_part(&mesh, quad, nn, tex, part, col);
    }
  }
  for (int e = 0; caps && e < 2; e++) {
    float r = e ? r1 : r0, nn[4][3];
    if (r < 0.01f)
      continue;
    for (int i = 0; i < 4; i++)
      for (int k = 0; k < 3; k++)
        nn[i][k] = e ? dir[k] : -dir[k];
    for (int i = 0; i + 2 < sides; i += 2) {
      int id[4] = { 0, i + 1, i + 2, i + 3 < sides ? i + 3 : i + 2 };
      float quad[4][3], uv[4][2], c4[4][4];
      for (int j = 0; j < 4; j++) {
        float ang = 6.2831853f * (float)id[j] / (float)sides;
        for (int k = 0; k < 3; k++)
          quad[j][k] = (e ? b[k] : a[k]) + ring[id[j]][k] * r;
        tile_uv(tex, 0.5f + 0.5f * cosf(ang), 0.5f + 0.5f * sinf(ang), uv[j]);
        memcpy(c4[j], col, sizeof col);
      }
      quad_add(&mesh, quad, nn, uv, c4);
    }
  }
  mark_quads(from, DIR_ANY);
}

static void decal_uv(const float c[3], const float right[3], const float up[3], float w, float h, const float uv[4][2],
                     const float t[3], float alpha)
{
  uint32_t from = mesh.vert_count;
  float quad[4][3], n[4][3], col[4][4], face[3];
  cross3(right, up, face);
  for (int i = 0; i < 4; i++) {
    float su = (i == 1 || i == 2) ? w * 0.5f : -w * 0.5f, sv = i >= 2 ? h * 0.5f : -h * 0.5f;
    for (int k = 0; k < 3; k++) {
      quad[i][k] = c[k] + right[k] * su + up[k] * sv;
      n[i][k] = face[k]; // for the light; becomes N_DECAL afterwards
      col[i][k] = t[k];
    }
    col[i][3] = alpha;
  }
  quad_add(&mesh, quad, n, uv, col);
  mark_quads(from, DIR_DECAL);
}

void decal(const float c[3], const float right[3], const float up[3], float w, float h, int tex, const float t[3],
           float alpha)
{
  float uv[4][2];
  tile_uv(tex, 0, 0, uv[0]);
  tile_uv(tex, 1, 0, uv[1]);
  tile_uv(tex, 1, 1, uv[2]);
  tile_uv(tex, 0, 1, uv[3]);
  decal_uv(c, right, up, w, h, uv, t, alpha);
}

#define DECAL_GAP 0.022f // clear of the 1/24 m grid's rounding and of a box's growth

void floor_decal(float x, float y, float z, float yaw, float w, float h, int tex, const float t[3], float alpha)
{
  float up[3] = { sinf(yaw), 0, -cosf(yaw) }, right[3] = { cosf(yaw), 0, sinf(yaw) };
  decal(V3(x, snap24(y) + DECAL_GAP, z), right, up, w, h, tex, t, alpha);
}

static void wall_axes(int face, float c[3], float right[3])
{
  static const float n[6][3] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
  cross3(V3(0, 1, 0), n[face], right);
  int a = face / 2;
  c[a] = snap24(c[a]) + n[face][a] * DECAL_GAP;
}

void wall_decal(float x, float y, float z, int face, float w, float h, int tex, const float t[3], float alpha)
{
  float c[3] = { x, y, z }, right[3];
  wall_axes(face, c, right);
  decal(c, right, V3(0, 1, 0), w, h, tex, t, alpha);
}

void wall_text(float x, float y, float z, int face, float size, const char *s, const float t[3])
{
  float c[3] = { x, y, z }, right[3], cw = size * (float)GLYPH_W / (float)GLYPH_H;
  wall_axes(face, c, right);
  float at = -cw * (float)text_len(s) * 0.5f + cw * 0.5f;
  int cp;
  while ((cp = utf8_next(&s)) != 0) {
    int gx, gy;
    atlas_glyph(cp, &gx, &gy);
    float u0 = ((float)gx + 0.02f) / GAME_ATLAS_SIZE, u1 = ((float)gx + 7.98f) / GAME_ATLAS_SIZE;
    float v0 = ((float)gy + 0.02f) / GAME_ATLAS_SIZE, v1 = ((float)gy + 11.98f) / GAME_ATLAS_SIZE;
    const float uv[4][2] = { { u0, v1 }, { u1, v1 }, { u1, v0 }, { u0, v0 } };
    if (cp != ' ')
      decal_uv(V3(c[0] + right[0] * at, c[1], c[2] + right[2] * at), right, V3(0, 1, 0), cw, size, uv, t, 1.0f);
    at += cw;
  }
}

void lamp(float x, float y, float z, const float color[3], float radius, int shaft, float shaft_y)
{
  if (lamp_count >= (int)(sizeof lamps / sizeof lamps[0]))
    return;
  Lamp *l = &lamps[lamp_count++];
  *l = (Lamp){ .pos = { x, y, z }, .color = { color[0], color[1], color[2] }, .radius = radius,
               .shaft = (uint8_t)shaft, .shaft_y = shaft_y };
}

// ---------------------------------------------------------------------------
// Grid of solid boxes, seen from above
// ---------------------------------------------------------------------------
#define GRID_M 4.0f
#define GRID_W 68
#define GRID_H 78
static const float grid_x0 = -104.0f, grid_z0 = -224.0f;
static uint32_t grid_start[GRID_W * GRID_H + 1];
static uint16_t grid_items[120000];
static uint16_t train_boxes[64];
static int train_box_count;

static int grid_x(float x) { return (int)clampf((x - grid_x0) / GRID_M, 0.0f, GRID_W - 1.0f); }
static int grid_z(float z) { return (int)clampf((z - grid_z0) / GRID_M, 0.0f, GRID_H - 1.0f); }

static bool grid_build(void)
{
  memset(grid_start, 0, sizeof grid_start);
  train_box_count = 0;
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 0; i < box_count; i++) {
      const Box *b = &boxes[i];
      if (b->kind == BK_TRAIN) {
        if (pass == 0 && b->solid && train_box_count < 64)
          train_boxes[train_box_count++] = (uint16_t)i;
        continue;
      }
      if (!b->solid)
        continue;
      for (int z = grid_z(b->min[2]); z <= grid_z(b->max[2]); z++)
        for (int x = grid_x(b->min[0]); x <= grid_x(b->max[0]); x++) {
          uint32_t *slot = &grid_start[z * GRID_W + x + 1];
          if (pass == 0)
            (*slot)++;
          else if (grid_start[z * GRID_W + x] < sizeof grid_items / sizeof grid_items[0])
            grid_items[grid_start[z * GRID_W + x]++] = (uint16_t)i;
        }
    }
    if (pass == 0) {
      for (int c = 0; c < GRID_W * GRID_H; c++)
        grid_start[c + 1] += grid_start[c];
      if (grid_start[GRID_W * GRID_H] > sizeof grid_items / sizeof grid_items[0])
        return false;
    }
  }
  // The filling pass moved every start to its cell's end: shift them back.
  for (int c = GRID_W * GRID_H; c > 0; c--)
    grid_start[c] = grid_start[c - 1];
  grid_start[0] = 0;
  return true;
}

void box_bounds(const Box *b, float lo[3], float hi[3])
{
  memcpy(lo, b->min, sizeof b->min);
  memcpy(hi, b->max, sizeof b->max);
  if (b->kind == BK_TRAIN) {
    lo[0] += train_offset;
    hi[0] += train_offset;
  }
}

float box_top(const Box *b, const float p[3], float radius, float normal[3])
{
  float lo[3],hi[3];box_bounds(b,lo,hi);
  if (normal) {
    normal[0] = normal[2] = 0;
    normal[1] = 1;
  }
  if (b->poly)
    return poly_top_max(b->poly, p[0] - radius, p[2] - radius, p[0] + radius, p[2] + radius, normal);
  return geo_top_max(lo,hi,b->shape,b->displacement,p[0]-radius,p[2]-radius,p[0]+radius,p[2]+radius,normal);
}
bool box_touches(const Box *b,const float p[3],float radius,float tall)
{
  if(b->broken || !b->solid)return false;
  float lo[3],hi[3];box_bounds(b,lo,hi);
  if (b->poly)
    return poly_overlap(b->poly, p, radius, tall);
  return geo_body_touches(lo,hi,b->shape,b->displacement,p,radius,tall);
}

static uint32_t seen_stamp[MAX_BOXES], stamp;

int world_near(const float lo[3], const float hi[3], uint16_t *out, int max)
{
  int n = 0;
  stamp++;
  for (int z = grid_z(lo[2]); z <= grid_z(hi[2]); z++)
    for (int x = grid_x(lo[0]); x <= grid_x(hi[0]); x++)
      for (uint32_t i = grid_start[z * GRID_W + x]; i < grid_start[z * GRID_W + x + 1]; i++) {
        int id = grid_items[i];
        const Box *b = &boxes[id];
        if (seen_stamp[id] == stamp || b->broken || b->min[0] > hi[0] || b->max[0] < lo[0] || b->min[1] > hi[1] ||
            b->max[1] < lo[1] || b->min[2] > hi[2] || b->max[2] < lo[2])
          continue;
        seen_stamp[id] = stamp;
        if (n < max)
          out[n++] = (uint16_t)id;
      }
  for (int i = 0; i < train_box_count && n < max; i++) {
    float tlo[3], thi[3];
    box_bounds(&boxes[train_boxes[i]], tlo, thi);
    if (tlo[0] <= hi[0] && thi[0] >= lo[0] && tlo[1] <= hi[1] && thi[1] >= lo[1] && tlo[2] <= hi[2] && thi[2] >= lo[2])
      out[n++] = train_boxes[i];
  }
  return n;
}

static bool inside(const Box *b, const float p[3])
{
  if (b->poly)
    return poly_contains(b->poly, p);
  return p[0] > b->min[0] && p[0] < b->max[0] && p[1] > b->min[1] && p[1] < b->max[1] && p[2] > b->min[2] &&
         p[2] < b->max[2] && p[1] < geo_top(b->min,b->max,b->shape,b->displacement,p[0],p[2],NULL);
}

// The opaque, unmoving box around a point, or NULL.
static const Box *box_around(const float p[3])
{
  int c = grid_z(p[2]) * GRID_W + grid_x(p[0]);
  for (uint32_t i = grid_start[c]; i < grid_start[c + 1]; i++) {
    const Box *b = &boxes[grid_items[i]];
    if (!b->hidden && b->kind == BK_SOLID && inside(b, p))
      return b;
  }
  return NULL;
}

bool world_blocked(const float p[3])
{
  int c = grid_z(p[2]) * GRID_W + grid_x(p[0]);
  for (uint32_t i = grid_start[c]; i < grid_start[c + 1]; i++) {
    const Box *b = &boxes[grid_items[i]];
    if (!b->broken && !b->hidden && inside(b, p))
      return true;
  }
  return false;
}

float world_floor(const float p[3], float reach)
{
  float best = -1000.0f;
  int c = grid_z(p[2]) * GRID_W + grid_x(p[0]);
  for (uint32_t i = grid_start[c]; i < grid_start[c + 1]; i++) {
    const Box *b = &boxes[grid_items[i]];
    if (!b->broken && !b->hidden && p[0] > b->min[0] && p[0] < b->max[0] && p[2] > b->min[2] && p[2] < b->max[2]) {
      float top = b->poly ? poly_top_max(b->poly, p[0], p[2], p[0], p[2], NULL)
                          : geo_top(b->min, b->max, b->shape, b->displacement, p[0], p[2], NULL);
      if(top<=p[1]+0.05f && top>p[1]-reach && top>best)best=top;
    }
  }
  return best;
}

// ---------------------------------------------------------------------------
// Light: grey sky, a weak sun behind it, lamps, and dark corners
// ---------------------------------------------------------------------------
static bool sky_above(const float p[3])
{
  int c = grid_z(p[2]) * GRID_W + grid_x(p[0]);
  for (uint32_t i = grid_start[c]; i < grid_start[c + 1]; i++) {
    const Box *b = &boxes[grid_items[i]];
    if (!b->hidden &&
        (b->poly ? poly_top_max(b->poly, p[0], p[2], p[0], p[2], NULL)
                 : geo_top(b->min, b->max, b->shape, b->displacement, p[0], p[2], NULL)) > p[1] &&
        p[0] > b->min[0] && p[0] < b->max[0] && p[2] > b->min[2] && p[2] < b->max[2])
      return false;
  }
  return true;
}

static bool lamp_reaches(const float p[3], const float l[3], float d)
{
  int n = (int)(d / 0.45f);
  for (int i = 1; i < n; i++) {
    float t = (float)i / (float)n;
    if (box_around(V3(lerpf(p[0], l[0], t), lerpf(p[1], l[1], t), lerpf(p[2], l[2], t))))
      return false;
  }
  return true;
}

static void add_lamps(const float p[3], const float *n, float out[3])
{
  for (int i = 0; i < lamp_count; i++) {
    const Lamp *l = &lamps[i];
    float d[3] = { l->pos[0] - p[0], l->pos[1] - p[1], l->pos[2] - p[2] };
    float d2 = dot3(d, d);
    if (d2 > l->radius * l->radius)
      continue;
    float len = sqrtf(d2) + 1e-4f, fall = 1.0f - len / l->radius;
    float face = n ? clampf(dot3(d, n) / len * 0.8f + 0.2f, 0.0f, 1.0f) : 0.7f;
    if (face <= 0.0f || !lamp_reaches(p, l->pos, len))
      continue;
    for (int k = 0; k < 3; k++)
      out[k] += l->color[k] * fall * fall * face * 1.6f;
  }
}

static const float sky_color[3] = { 0.55f, 0.575f, 0.61f }, room_color[3] = { 0.30f, 0.31f, 0.31f };

static void bake_vertex(GameVertex *v)
{
  const float *n = v->normal;
  float p[3], t[3], b[3];
  for (int k = 0; k < 3; k++)
    p[k] = v->pos[k] + n[k] * 0.12f;
  frame_of(n, t, b);
  // Openness: is there anything solid close in front of the surface?
  static const float probe[8][4] = { { 0.5f, 0, 0.30f, 0.085f },    { -0.5f, 0, 0.30f, 0.085f }, { 0, 0.5f, 0.30f, 0.085f },
                                     { 0, -0.5f, 0.30f, 0.085f },   { 1.2f, 1.2f, 0.9f, 0.06f }, { -1.2f, 1.2f, 0.9f, 0.06f },
                                     { 1.2f, -1.2f, 0.9f, 0.06f },  { -1.2f, -1.2f, 0.9f, 0.06f } };
  float open = 1.0f;
  for (int i = 0; i < 8; i++) {
    float q[3];
    for (int k = 0; k < 3; k++)
      q[k] = p[k] + t[k] * probe[i][0] + b[k] * probe[i][1] + n[k] * probe[i][2];
    if (box_around(q))
      open -= probe[i][3];
  }
  // How much sky: three looks straight up, further and further from the wall.
  float sky = 0.0f;
  static const float out_by[3] = { 0.15f, 1.6f, 4.0f };
  for (int i = 0; i < 3; i++) {
    bool flat = fabsf(n[1]) > 0.7f;
    float q[3] = { p[0] + (flat ? (i == 1 ? 1.5f : (i == 2 ? -1.5f : 0.0f)) : n[0] * out_by[i]), p[1] + 0.05f,
                   p[2] + (flat ? (i == 1 ? 1.5f : (i == 2 ? -1.5f : 0.0f)) : n[2] * out_by[i]) };
    sky += sky_above(q) ? 1.0f / 3.0f : 0.0f;
  }
  static const float sun[3] = { 0.367f, 0.892f, 0.262f };
  float side = n[1] < 0.0f ? 1.0f + 0.35f * n[1] : 1.0f;
  float direct = clampf(dot3(n, sun), 0.0f, 1.0f) * 0.52f * sky;
  float light[3];
  for (int k = 0; k < 3; k++)
    light[k] = (lerpf(room_color[k], sky_color[k], sky) * side + direct) * open;
  add_lamps(p, n, light);
  for (int k = 0; k < 3; k++)
    v->color[k] *= fminf(light[k], 1.7f);
}

void world_light(const float p[3], float out[3])
{
  bool sky = sky_above(p);
  for (int k = 0; k < 3; k++)
    out[k] = sunlight ? active_ambient[k] * active_ambient_intensity +
                       (sky ? active_sun.color[k] * active_sun.intensity * 0.5f : 0)
                      : sky ? sky_color[k] + 0.28f : room_color[k] + 0.12f;
  add_lamps(p, NULL, out);
}

// ---------------------------------------------------------------------------
// Boxes -> quads
// ---------------------------------------------------------------------------
int column_kind(const Box *b, int face, int column)
{
  static const uint8_t kinds[10] = { COL_WINDOWS, COL_BALCONY, COL_WINDOWS, COL_BALCONY, COL_STAIR,
                                     COL_WINDOWS, COL_BALCONY, COL_BLANK, COL_WINDOWS, COL_BALCONY };
  return kinds[(column + b->seed * 3 + face) % 10];
}

static int pick_window(uint32_t r)
{
  return r < 74 ? T_WIN_DARK : r < 132 ? T_WIN_CURTAIN : r < 176 ? T_WIN_WARM : r < 212 ? T_WIN_WARM2
         : r < 228 ? T_WIN_COLD : r < 240 ? T_WIN_TV : r < 248 ? T_WIN_BOARD : T_WIN_DARK;
}

static int pick_tile(const Box *b, int face, int tex, int iu, int iv)
{
  if (tex < M_PANEL || tex > M_FAR)
    return tex;
  uint32_t r = hash2(iu * 3 + b->seed, iv * 5 + face, 17);
  if (tex == M_KHRUSH) {
    if (iv == 0 && iu % 4 == 1)
      return T_DOORWAY;
    return iu % 4 == 1 ? T_WIN_STAIR : pick_window(r);
  }
  if (tex == M_FAR)
    return pick_window(r < 150 ? r : r * 5 % 256);
  int kind = column_kind(b, face, iu);
  if (kind == COL_STAIR)
    return T_WIN_STAIR;
  if (kind == COL_BLANK)
    return T_BLANK;
  if (kind == COL_BALCONY)
    return r % 7 == 0 ? T_GLAZED_LIT : (r % 7 < 3 ? T_GLAZED : (r % 7 == 3 ? T_BALC_LIT : T_BALC_IN));
  return pick_window(r);
}

int world_face_tile(const LevelBrush *b, int face, int material, int u, int v) {
  Box context = {.seed = b->seed};
  memcpy(context.min, b->min, sizeof context.min);
  memcpy(context.max, b->max, sizeof context.max);
  return pick_tile(&context, face % 6, material, u, v);
}

// Tiles along an edge: a whole number of panels, stretched a little to fit, so
// windows are never cut in half. Short edges show just part of one tile.
static int tile_count(float size) { return size < 2.4f ? 1 : (int)(size / TILE_M + 0.5f); }

typedef struct {Quads *q;const Box *b;float shift;} ShapeMesh;
static bool shape_quad(const GeoQuad *g,void *ctx)
{
  ShapeMesh *s=ctx;const Box *b=s->b;
  if (g->mapped) {
    float n[4][3], uv[4][2], col[4][4];
    uint32_t from = s->q->vert_count;
    for (int j = 0; j < 4; j++) {
      memcpy(n[j], g->normal[j], sizeof n[j]);
      norm3(n[j]);
      for (int k = 0; k < 3; k++)
        col[j][k] = b->tint[k];
      col[j][3] = 1;
      tile_uv(pick_tile(b, g->face % 6, g->material, g->repeat_u, g->repeat_v), g->uv[j][0], g->uv[j][1],
              uv[j]);
    }
    quad_add(s->q, g->p, n, uv, col);
    if (s->q == &mesh)
      mark_quads(from, DIR_ANY);
    return !s->q->full;
  }
  float du[3],dv[3];for(int k=0;k<3;k++){du[k]=(g->p[1][k]-g->p[0][k]+g->p[2][k]-g->p[3][k])*0.5f;dv[k]=(g->p[3][k]-g->p[0][k]+g->p[2][k]-g->p[1][k])*0.5f;}
  int nu=b->shape==LS_DISPLACEMENT?1:tile_count(sqrtf(dot3(du,du)))*b->fine;
  int nv=b->shape==LS_DISPLACEMENT?1:tile_count(sqrtf(dot3(dv,dv)))*b->fine;
  uint32_t from=s->q->vert_count;
  for(int y=0;y<nv && !s->q->full;y++)for(int x=0;x<nu && !s->q->full;x++){
    float p[4][3],n[4][3],uv[4][2],col[4][4];
    for(int j=0;j<4;j++){
      float u=(float)(x+(j==1||j==2))/nu,v=(float)(y+(j>=2))/nv;
      for(int k=0;k<3;k++){
        p[j][k]=lerpf(lerpf(g->p[0][k],g->p[1][k],u),lerpf(g->p[3][k],g->p[2][k],u),v);
        n[j][k]=lerpf(lerpf(g->normal[0][k],g->normal[1][k],u),lerpf(g->normal[3][k],g->normal[2][k],u),v);
        col[j][k]=b->tint[k];
      }
      p[j][0]+=s->shift;norm3(n[j]);col[j][3]=1;
      float a=(float)((x%b->fine)+(j==1||j==2))/b->fine,c=(float)((y%b->fine)+(j>=2))/b->fine;
      if(b->shape==LS_DISPLACEMENT){a=g->uv[j][0];c=g->uv[j][1];}
      tile_uv(pick_tile(b, g->face, g->material, x / b->fine, y / b->fine), a, c, uv[j]);
    }
    quad_add(s->q,p,n,uv,col);
  }
  if(s->q==&mesh)mark_quads(from,DIR_ANY);
  return !s->q->full;
}

static void box_quads(Quads *q, const Box *b, float shift, bool cull)
{
  emission_owner = b->source ? b->source->id : 0;
  if (b->shape != LS_BOX || (b->source && geo_has_uv(b->source))) {
    LevelBrush brush={0};memcpy(brush.min,b->min,sizeof brush.min);memcpy(brush.max,b->max,sizeof brush.max);
    if (b->source)
      brush = *b->source;
    else {
      brush.shape = b->shape;
      brush.skip = b->skip;
      brush.fine = b->fine;
      memcpy(brush.tex, b->tex, sizeof brush.tex);
    }
    ShapeMesh context = {q, b, shift};
    if (!geo_surface_visit(&brush, b->displacement, b->poly, shape_quad, &context))
      q->full = true;
    return;
  }
  /* PMAP authoring coordinates are shared with editor, convex shapes and
   * collision. Never apply the embedded legacy scene's render-only snap/grow
   * to just the Box half of a Box/Convex seam. */
  float lo[3], hi[3];
  for (int k = 0; k < 3; k++) {
    lo[k] = b->source ? b->min[k] : snap24(b->min[k]) - b->grow;
    hi[k] = b->source ? b->max[k] : snap24(b->max[k]) + b->grow;
  }
  for (int f = 0; f < 6 && !q->full; f++) {
    if (b->skip & (1u << f))
      continue;
    const FaceDef *fd = &face_defs[f];
    int na = fd->n_axis, ua = fd->u_axis, va = fd->v_axis, tex = b->tex[f];
    bool is_sign = tex >= T_MAGNIT && tex < M_PANEL;
    float su = hi[ua] - lo[ua], sv = hi[va] - lo[va];
    int nu = is_sign ? 1 : tile_count(su), nv = is_sign ? 1 : tile_count(sv), fine = b->fine;
    float fu1 = is_sign || su >= 2.4f ? 1.0f : su / TILE_M, fv1 = is_sign || sv >= 2.4f ? 1.0f : sv / TILE_M;
    float n[4][3] = { { 0 } }, col[4] = { b->tint[0], b->tint[1], b->tint[2], 1 };
    for (int i = 0; i < 4; i++)
      n[i][na] = fd->n_sign;
    uint32_t from = q->vert_count;
    for (int iv = 0; iv < nv * fine && !q->full; iv++)
      for (int iu = 0; iu < nu * fine && !q->full; iu++) {
        // iu runs along +u of the picture.
        float a0 = (float)iu / (float)(nu * fine), a1 = (float)(iu + 1) / (float)(nu * fine);
        float b0 = (float)iv / (float)(nv * fine), b1 = (float)(iv + 1) / (float)(nv * fine);
        float quad[4][3], mid[3] = { 0, 0, 0 };
        for (int i = 0; i < 4; i++) {
          float fu = (i == 1 || i == 2) ? a1 : a0, fv = i >= 2 ? b1 : b0;
          quad[i][na] = fd->n_sign > 0 ? hi[na] : lo[na];
          quad[i][ua] = fd->u_sign > 0 ? lo[ua] + su * fu : hi[ua] - su * fu;
          quad[i][va] = fd->v_sign > 0 ? lo[va] + sv * fv : hi[va] - sv * fv;
          for (int k = 0; k < 3; k++)
            mid[k] += quad[i][k] * 0.25f;
        }
        if (cull) { // wholly buried in one other box: nobody can ever see it
          /* Authored panels may be removed only when the entire real panel
           * is strictly inside one convex occluder. Outward probes or shrunk
           * corners can hide exposed strips and create runtime-only holes.
           * Open/skipped shells and non-convex heightfields cannot prove it. */
          if (!b->source) mid[na] += fd->n_sign * 0.03f;
          int c = grid_z(mid[2]) * GRID_W + grid_x(mid[0]);
          bool buried = false;
          for (uint32_t i = grid_start[c]; i < grid_start[c + 1] && !buried; i++) {
            const Box *o = &boxes[grid_items[i]];
            if (o == b || o->hidden || o->kind != BK_SOLID ||
                (b->source && (o->shape == LS_DISPLACEMENT || o->skip)) || !inside(o, mid))
              continue;
            buried = true;
            for (int j = 0; j < 4 && buried; j++) {
              float p[3];
              if (b->source) memcpy(p, quad[j], sizeof p);
              else {
                for (int k = 0; k < 3; k++) p[k] = lerpf(quad[j][k], mid[k], 0.01f);
                p[na] = mid[na];
              }
              buried = inside(o, p);
            }
          }
          if (buried)
            continue;
        }
        for (int i = 0; i < 4; i++)
          quad[i][0] += shift;
        float part[4] = { fu1 * (float)(iu % fine) / (float)fine, fv1 * (float)(iv % fine) / (float)fine,
                          fu1 * (float)(iu % fine + 1) / (float)fine, fv1 * (float)(iv % fine + 1) / (float)fine };
        quad_part(q, quad, n, pick_tile(b, f, tex, iu / fine, iv / fine), part, col);
      }
    if (q == &mesh)
      mark_quads(from, f);
  }
}

// Two boxes whose faces look the same way from the same plane, and overlap in
// it, would z-fight: each box grows by a step no such neighbour already uses.
static bool boxes_fight(const Box *a, const Box *b)
{
  const float touch = 1.0f / 24.0f; // the render grid can close a gap this small
  for (int k = 0; k < 3; k++) {
    int u = (k + 1) % 3, v = (k + 2) % 3;
    if (a->min[k] >= b->max[k] + touch || b->min[k] >= a->max[k] + touch)
      return false;
    bool overlap = a->min[u] < b->max[u] + touch && b->min[u] < a->max[u] + touch && a->min[v] < b->max[v] + touch &&
                   b->min[v] < a->max[v] + touch;
    if (overlap && (fabsf(a->min[k] - b->min[k]) < touch || fabsf(a->max[k] - b->max[k]) < touch))
      return true;
  }
  return false;
}

static void assign_growth(void)
{
  static uint8_t step[MAX_BOXES];
  growth_steps = 0;
  for (int i = 0; i < box_count; i++) {
    step[i] = 0;
    if (boxes[i].hidden)
      continue;
    uint32_t used = 0;
    for (int j = 0; j < i; j++)
      if (!boxes[j].hidden && boxes_fight(&boxes[i], &boxes[j]))
        used |= 1u << step[j];
    while (step[i] < 31 && (used & (1u << step[i])))
      step[i]++;
    if (step[i] + 1 > growth_steps)
      growth_steps = step[i] + 1;
    boxes[i].grow = 0.001f + 0.0025f * (float)step[i];
  }
}

// Boards and train: lit with the rest and drawn from the static mesh. Only once
// the train moves are its quads copied into the frame, shifted.
typedef struct {
  uint32_t vert, vert_end; // in mesh_verts
  uint32_t first, end;     // in mesh_indices
  float lo[3], hi[3];
} Group;
static Group boards, train;

// The sorted mesh ends where the boards begin.
static void add_group(Group *g, int kind)
{
  *g = (Group){ .vert = mesh.vert_count, .first = mesh.index_count, .lo = { 1e9f, 1e9f, 1e9f }, .hi = { -1e9f, -1e9f, -1e9f } };
  for (int i = 0; i < box_count; i++)
    if (boxes[i].kind == kind && !boxes[i].hidden)
      box_quads(&mesh, &boxes[i], 0.0f, false);
  g->vert_end = mesh.vert_count;
  g->end = mesh.index_count;
  for (uint32_t i = g->vert; i < g->vert_end; i++) {
    for (int k = 0; k < 3; k++) {
      g->lo[k] = fminf(g->lo[k], mesh_verts[i].pos[k]);
      g->hi[k] = fmaxf(g->hi[k], mesh_verts[i].pos[k]);
    }
  }
}

static void sort_mesh(void)
{
  uint32_t quads = mesh.vert_count / 4;
  static uint16_t quad_cell[MAX_QUADS];
  static uint32_t count[CELLS * DIRS + 1];
  memset(count, 0, sizeof count);
  for (int c = 0; c < CELLS; c++)
    for (int k = 0; k < 3; k++)
      cells[c].lo[k] = 1e9f, cells[c].hi[k] = -1e9f;
  for (uint32_t q = 0; q < quads; q++) {
    const GameVertex *v = &mesh_verts[q * 4];
    int at[3];
    static const int size[3] = { CELLS_X, CELLS_Y, CELLS_Z };
    for (int k = 0; k < 3; k++)
      at[k] = (int)clampf(((v[0].pos[k] + v[2].pos[k]) * 0.5f - cell_origin[k]) / CELL_M, 0.0f, (float)size[k] - 1.0f);
    int c = (at[2] * CELLS_X + at[0]) * CELLS_Y + at[1];
    quad_cell[q] = (uint16_t)c;
    count[c * DIRS + quad_dir[q] + 1] += 6;
    for (int i = 0; i < 4; i++)
      for (int k = 0; k < 3; k++) {
        cells[c].lo[k] = fminf(cells[c].lo[k], v[i].pos[k]);
        cells[c].hi[k] = fmaxf(cells[c].hi[k], v[i].pos[k]);
      }
  }
  for (int i = 0; i < CELLS * DIRS; i++)
    count[i + 1] += count[i];
  for (int c = 0; c < CELLS; c++)
    for (int d = 0; d <= DIRS; d++)
      cells[c].first[d] = count[c * DIRS + d];
  for (uint32_t q = 0; q < quads; q++) {
    uint32_t *at = &count[quad_cell[q] * DIRS + quad_dir[q]];
    memcpy(&sort_buffer[*at], &mesh_indices[q * 6], 6 * sizeof(uint32_t));
    *at += 6;
  }
  memcpy(mesh_indices, sort_buffer, quads * 6 * sizeof(uint32_t));
}

static void world_clear(void)
{
  lighting_bake_release(applied_bake); applied_bake = NULL;
  sunlight = false; emission_owner = static_quads = 0;
  box_count = lamp_count = 0;
  train_offset = 0.0f;
  mesh.vert_count = mesh.index_count = 0;
  mesh.full = false;
}

static bool world_finish(const Level *level, bool unlit)
{
  assign_growth();
  if (!grid_build()) return false;
  for (int i = 0; i < box_count && !mesh.full; i++)
    if (!boxes[i].hidden && boxes[i].kind == BK_SOLID)
      box_quads(&mesh, &boxes[i], 0.0f, true);
  if (mesh.full) return false;
  static_quads = mesh.vert_count / 4;
  sort_mesh();
  unsigned solid_ranges = 2, decal_ranges = 0;
  for (int c = 0; c < CELLS; c++) {
    for (int d = 0; d <= DIR_ANY; d++)
      solid_ranges += cells[c].first[d] != cells[c].first[d + 1];
    decal_ranges += cells[c].first[DIR_DECAL] != cells[c].first[DIR_DECAL + 1];
  }
  if (solid_ranges > GAME_MAX_RANGES || decal_ranges > GAME_MAX_RANGES) return false;
  add_group(&boards, BK_BOARDS);
  add_group(&train, BK_TRAIN);
  if (mesh.full || train.vert_end - train.vert > 8000) return false;
  if (unlit) return true;
  const LevelEntity *sun = level ? lighting_sun(level) : NULL;
  if (sun) {
    sunlight = true; active_sun = *sun;
    memcpy(active_ambient, level->ambient_color, sizeof active_ambient);
    active_ambient_intensity = level->ambient_intensity;
    LightMesh raw; world_light_mesh(&raw);
    if (lighting_current(level) && level->bake->quad_count == raw.quad_count &&
        level->bake->mesh_signature == lighting_mesh_signature(&raw))
      applied_bake = lighting_bake_retain(level->bake);
  }
  for (uint32_t i = 0; i < mesh.vert_count; i++) {
    GameVertex *v = &mesh_verts[i];
    if (applied_bake && applied_bake->charts[i / 4].w)
      lighting_chart_uv(applied_bake, i / 4, (int)(i % 4), v->light_uv);
    else if (sun) {
      float light[3]; lighting_unshadowed(level, v->pos, v->normal, light);
      for (int k = 0; k < 3; k++) v->color[k] *= fminf(light[k], LIGHTMAP_RANGE);
    } else bake_vertex(v);
    if (quad_dir[i / 4] == DIR_DECAL) memcpy(v->normal, N_DECAL, sizeof N_DECAL);
  }
  return true;
}

void world_build(void)
{
  world_clear();
  map_build();
  (void)world_finish(NULL, false);
}

static bool build_level(const Level *l, bool unlit)
{
  world_clear();
  level_apply_world(l);
  for (int i = 0; i < l->surface_count; i++) {
    const LevelSurface *s = &l->surfaces[i];
    float c[4][3], n[4][3], uv[4][2], color[4][4];
    for (int j = 0; j < 4; j++) {
      memcpy(c[j], s->v[j].pos, sizeof c[j]);
      memcpy(n[j], s->v[j].normal, sizeof n[j]);
      memcpy(uv[j], s->v[j].uv, sizeof uv[j]);
      memcpy(color[j], s->v[j].color, sizeof color[j]);
    }
    uint32_t from = mesh.vert_count;
    quad_add(&mesh, c, n, uv, color);
    mark_quads(from, s->direction);
  }
  return world_finish(l, unlit);
}
bool world_build_level(const Level *l) { return build_level(l, false); }
bool world_build_level_unlit(const Level *l) { return build_level(l, true); }
void world_light_mesh(LightMesh *m)
{
  *m = (LightMesh){ mesh_verts, quad_dir, quad_owner, mesh.vert_count / 4, static_quads };
}
const uint32_t *game_lightmap_pixels(unsigned *w, unsigned *h)
{
  if (w) *w = applied_bake ? applied_bake->width : 0;
  if (h) *h = applied_bake ? applied_bake->height : 0;
  return applied_bake ? applied_bake->pixels : NULL;
}

bool world_export_legacy(const char *path, LevelError *error)
{
  Level l; level_init(&l);
  world_clear();
  map_build();
  bool ok = level_capture_legacy(&l, mesh_verts, quad_dir, mesh.vert_count / 4);
  if (!ok && error) {
    error->line = 0;
    strcpy(error->message, "cannot capture legacy map (memory or detail budget)");
  }
  if (ok) ok = level_save(path, &l, error);
  level_free(&l);
  (void)world_finish(NULL, false);
  return ok;
}

void game_world_mesh(GameMesh *out)
{
  *out = (GameMesh){ mesh_verts, mesh_indices, mesh.vert_count, mesh.index_count };
}

// ---------------------------------------------------------------------------
// What the camera can see this frame: the view pyramid and the fog distance
// ---------------------------------------------------------------------------
static struct {
  float eye[3];
  float plane[5][3]; // inward normals through the eye: left, right, bottom, top, front
  float dist;
} view;

static void view_setup(const float eye[3], const float fwd[3], float aspect, float dist)
{
  float rl = sqrtf(fwd[0] * fwd[0] + fwd[2] * fwd[2]); // pitch is clamped short of vertical
  float right[3] = { -fwd[2] / rl, 0.0f, fwd[0] / rl }, up[3];
  cross3(right, fwd, up);
  float th = tanf(0.5f), tw = th * aspect; // both backends: 1 rad vertical FOV
  for (int k = 0; k < 3; k++) {
    view.eye[k] = eye[k];
    view.plane[0][k] = fwd[k] * tw + right[k];
    view.plane[1][k] = fwd[k] * tw - right[k];
    view.plane[2][k] = fwd[k] * th + up[k];
    view.plane[3][k] = fwd[k] * th - up[k];
    view.plane[4][k] = fwd[k];
  }
  view.dist = dist;
}

static float view_dist2(const float lo[3], const float hi[3])
{
  float d2 = 0.0f;
  for (int k = 0; k < 3; k++) {
    float d = lo[k] > view.eye[k] ? lo[k] - view.eye[k] : (hi[k] < view.eye[k] ? view.eye[k] - hi[k] : 0.0f);
    d2 += d * d;
  }
  return d2;
}

// Conservative: false only when the box is wholly outside the picture or the fog.
bool view_sees(const float lo[3], const float hi[3])
{
  if (view_dist2(lo, hi) > view.dist * view.dist)
    return false;
  float c[3], h[3];
  for (int k = 0; k < 3; k++) {
    c[k] = (lo[k] + hi[k]) * 0.5f - view.eye[k];
    h[k] = (hi[k] - lo[k]) * 0.5f;
  }
  for (int i = 0; i < 5; i++) {
    const float *n = view.plane[i];
    if (dot3(n, c) + fabsf(n[0]) * h[0] + fabsf(n[1]) * h[1] + fabsf(n[2]) * h[2] < -0.05f)
      return false;
  }
  return true;
}

static void add_range(GameRange *r, uint32_t *n, uint32_t first, uint32_t end)
{
  if (first == end)
    return;
  if (*n && r[*n - 1].first + r[*n - 1].count == first)
    r[*n - 1].count += end - first;
  else if (*n < GAME_MAX_RANGES)
    r[(*n)++] = (GameRange){ first, end - first };
}

void world_frame(GameFrame *f, const float eye[3], const float fwd[3], float aspect, float dist)
{
  view_setup(eye, fwd, aspect, dist);
  static uint16_t order[CELLS];
  static float key[CELLS];
  int n = 0;
  for (int c = 0; c < CELLS; c++) {
    if (cells[c].first[0] == cells[c].first[DIRS] || !view_sees(cells[c].lo, cells[c].hi))
      continue;
    // Nearest first, so what is behind costs the GPU little.
    float d = view_dist2(cells[c].lo, cells[c].hi);
    int i = n++;
    for (; i > 0 && key[i - 1] > d; i--) {
      key[i] = key[i - 1];
      order[i] = order[i - 1];
    }
    key[i] = d;
    order[i] = (uint16_t)c;
  }
  f->solid_count = f->decal_count = 0;
  for (int i = 0; i < n; i++) {
    const Cell *c = &cells[order[i]];
    for (int d = 0; d <= DIR_ANY; d++) {
      int a = d / 2;
      if (d < DIR_ANY && (d % 2 == 0 ? eye[a] <= c->lo[a] : eye[a] >= c->hi[a]))
        continue; // every face in the group looks away
      add_range(f->solid, &f->solid_count, c->first[d], c->first[d + 1]);
    }
  }
  bool broken = false;
  for (int i = 0; i < box_count && !broken; i++)
    broken = boxes[i].kind == BK_BOARDS && boxes[i].broken;
  if (!broken && boards.first < boards.end && view_sees(boards.lo, boards.hi))
    add_range(f->solid, &f->solid_count, boards.first, boards.end);
  if (train_offset <= 0.0f && train.first < train.end && view_sees(train.lo, train.hi))
    add_range(f->solid, &f->solid_count, train.first, train.end);
  for (int i = n - 1; i >= 0; i--) {
    const Cell *c = &cells[order[i]];
    add_range(f->decal, &f->decal_count, c->first[DIR_DECAL], c->first[DIR_DECAL + 1]);
  }
}

void world_dynamic(Quads *q)
{
  uint32_t n = train.vert_end - train.vert, base = q->vert_count;
  if (train_offset <= 0.0f || base + n > q->vert_max ||
      !view_sees(V3(train.lo[0] + train_offset, train.lo[1], train.lo[2]), V3(train.hi[0] + train_offset, train.hi[1], train.hi[2])))
    return;
  memcpy(&q->verts[base], &mesh_verts[train.vert], n * sizeof(GameVertex));
  for (uint32_t i = 0; i < n; i++)
    q->verts[base + i].pos[0] += train_offset;
  for (uint32_t i = train.first; i < train.end; i++)
    q->indices[q->index_count++] = mesh_indices[i] - train.vert + base;
  q->vert_count += n;
}

void world_boards_debris(float center[3])
{
  float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
  for (int i = 0; i < box_count; i++)
    for (int k = 0; k < 3 && boxes[i].kind == BK_BOARDS; k++) {
      lo[k] = fminf(lo[k], boxes[i].min[k]);
      hi[k] = fmaxf(hi[k], boxes[i].max[k]);
    }
  for (int k = 0; k < 3; k++)
    center[k] = (lo[k] + hi[k]) * 0.5f;
}
