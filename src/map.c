// The map: what stands where. The climb, south to north and then east:
//   0 hall (y0) -> stairs -> bridge -> 1 Magnit terrace (y4.5) -> stairs behind
//   the shop -> 2 landing (y10.5) -> gallery -> ARCH -> 3 Krasnoe & Beloe yard
//   (y10.5) -> iron stairs, shop roof (y15.5), scaffold -> 4 east roof (y32) ->
//   5 Svetofor plateau (y32, boarded gate) -> 6 platform and train (y34.5).
// x grows east, z grows SOUTH, yaw 0 looks north, yaw 90 degrees looks east.
#include "world.h"

Checkpoint cps[LEVEL_MAX_CHECKPOINTS];
int cp_count;
Pickup pickups[LEVEL_MAX_PICKUPS];
int pickup_count;

float train_door[3];

static const float legacy_observers[][3] = { { 2, 0, -32 }, { 12.2f, 4.5f, -81 }, { 27, 10.5f, -116 },
                                    { 49, 32, -101 }, { 81, 32, -121 } };
float observer_start[LEVEL_MAX_OBSERVERS][3];
int observer_count;

static const Waypoint legacy_route[] = {
  { { 0, 0, -12 }, 0, "ИДИ НА СВЕТ, К ЛЕСТНИЦЕ" },
  { { 0, 4.5f, -49 }, 0, "ПОДНИМИСЬ ИЗ ЗАЛА" },
  { { -1.6f, 4.5f, -83.5f }, 0, "ПО МОСТУ К МАГНИТУ" },
  { { -2.5f, 4.5f, -92 }, 1, "ЛЕСТНИЦА СЛЕВА ОТ МАГНИТА" },
  { { -2.5f, 10.5f, -108 }, 1, "ВВЕРХ ПО ЛЕСТНИЦЕ" },
  { { 4.0f, 10.5f, -108 }, 2, "НАПРАВО, ПО ГАЛЕРЕЕ" },
  { { 14, 10.5f, -108 }, 2, "ПРЯМО, В АРКУ" },
  { { 27, 10.5f, -108 }, 2, "КРАСНОЕ И БЕЛОЕ ЗА АРКОЙ" },
  { { 25.0f, 10.5f, -99.6f }, 3, "ЖЕЛЕЗНАЯ ЛЕСТНИЦА СПРАВА" },
  { { 37.5f, 15.5f, -100.8f }, 3, "НА КРЫШУ МАГАЗИНА" },
  { { 42.4f, 15.5f, -101 }, 3, "ПО ДОСКЕ НА ЛЕСА" },
  { { 42.4f, 21, -113.4f }, 3, "ВВЕРХ ПО ЛЕСАМ" },
  { { 41, 26.5f, -101.6f }, 3, "ВВЕРХ ПО ЛЕСАМ" },
  { { 43, 32, -113.3f }, 3, "ЕЩЕ ПРОЛЕТ, И КРЫША" },
  { { 47, 32, -111 }, 3, "НА КРЫШУ" },
  { { 55, 32, -111 }, 4, "ПРОХОД В ПАРАПЕТЕ" },
  { { 64.2f, 32, -111 }, 4, "ЧЕРЕЗ ПРОЛОМ, ПРЯМО" },
  { { 67.5f, 32, -106 }, 4, "К СВЕТОФОРУ" },
  { { 74, 32, -104 }, 5, "ВОЗЬМИ ТЕЛЕЖКУ" },
  { { 83, 32, -112 }, 5, "РАЗГОНИСЬ И ПРОБЕЙ ДОСКИ" },
  { { 90, 34.5f, -111 }, 5, "НА ПЛАТФОРМУ" },
  { { 104, 34.5f, -113.8f }, 6, "В ДВЕРЬ ЭЛЕКТРИЧКИ" },
};
Waypoint route[LEVEL_MAX_WAYPOINTS];
int route_count;

static const float SODIUM[3] = { 1.0f, 0.62f, 0.26f };
static const float TUBE[3] = { 0.62f, 0.80f, 0.72f };
static const float SHOP[3] = { 0.95f, 0.88f, 0.72f };
static const float REDLIT[3] = { 0.95f, 0.22f, 0.20f };
#define YELLOW V3(1.25f, 0.98f, 0.28f)
#define PAINT V3(1.2f, 1.2f, 1.14f)
#define PI ((float)M_PI)

// ---------------------------------------------------------------------------
// Props
// ---------------------------------------------------------------------------
static void checkpoint(float x, float y, float z, float yaw)
{
  cps[cp_count++] = (Checkpoint){ { x, y, z }, yaw };
}

static void pickup(float x, float y, float z, int item)
{
  pickups[pickup_count] = (Pickup){ { x, y, z }, item, (float)pickup_count * 1.7f, false };
  pickup_count++;
}

// Handrail between two points, level or along a flight of stairs. Rises only
// along x or z. The collider is a hidden fence in steps.
static void rail(float x0, float y0, float z0, float x1, float y1, float z1, int tex)
{
  float dx = x1 - x0, dz = z1 - z0, len = sqrtf(dx * dx + dz * dz);
  int n = (int)ceilf(len / 1.7f);
  for (int i = 0; i <= n; i++) {
    float t = (float)i / (float)n, x = lerpf(x0, x1, t), y = lerpf(y0, y1, t), z = lerpf(z0, z1, t);
    deco(x - 0.03f, y - 0.1f, z - 0.03f, x + 0.03f, y + 1.02f, z + 0.03f, tex, WHITE);
  }
  beam(V3(x0, y0 + 1.04f, z0), V3(x1, y1 + 1.04f, z1), 0.08f, 0.06f, tex, WHITE);
  beam(V3(x0, y0 + 0.55f, z0), V3(x1, y1 + 0.55f, z1), 0.03f, 0.04f, tex, WHITE);
  int parts = fabsf(y1 - y0) < 0.1f ? 1 : (int)ceilf(fabsf(y1 - y0) / 0.4f);
  for (int i = 0; i < parts; i++) {
    float a = (float)i / (float)parts, b = (float)(i + 1) / (float)parts;
    float xa = lerpf(x0, x1, a), xb = lerpf(x0, x1, b), za = lerpf(z0, z1, a), zb = lerpf(z0, z1, b);
    float ya = lerpf(y0, y1, a), yb = lerpf(y0, y1, b);
    block(fminf(xa, xb) - 0.05f, fminf(ya, yb), fminf(za, zb) - 0.05f, fmaxf(xa, xb) + 0.05f, fmaxf(ya, yb) + 1.05f,
          fmaxf(za, zb) + 0.05f);
  }
}

enum { ST_CONCRETE, ST_IRON };

// A flight along x (axis 0) or z (axis 2), centred at c, from (a0,y0) to (a1,y1).
static void stairs(int axis, float c, float width, float a0, float y0, float a1, float y1, int style)
{
  // Enough steps for BOTH the rise (<= 0.45 m, inside step-up) and the tread.
  float run = fabsf(a1 - a0), rise = fabsf(y1 - y0);
  int n = (int)ceilf(fmaxf(run / 0.95f, rise / 0.45f));
  float thick = style == ST_IRON ? 0.09f : 0.55f;
  for (int i = 0; i < n; i++) {
    float top = lerpf(y0, y1, (float)(i + 1) / (float)n);
    float a = lerpf(a0, a1, (float)i / (float)n), b = lerpf(a0, a1, (float)(i + 1) / (float)n);
    Box *s = axis ? bx(c - width / 2, top - thick, a, c + width / 2, top, b, T_STAIRSIDE)
                  : bx(a, top - thick, c - width / 2, b, top, c + width / 2, T_STAIRSIDE);
    if (style == ST_IRON)
      faces(s, T_RUSTDARK, T_GRATE, T_RUSTDARK);
    else
      s->tex[F_PY] = T_STAIRS;
  }
  for (int e = -1; e <= 1; e += 2) { // stringers
    float side = c + (float)e * (width / 2 + 0.04f), low = style == ST_IRON ? 0.16f : 0.42f;
    float h = style == ST_IRON ? 0.22f : 0.5f;
    int tex = style == ST_IRON ? T_RUST : T_CONCRETE2;
    if (axis)
      beam(V3(side, y0 - low + 0.2f, a0), V3(side, y1 - low + 0.2f, a1), 0.12f, h, tex, WHITE);
    else
      beam(V3(a0, y0 - low + 0.2f, side), V3(a1, y1 - low + 0.2f, side), 0.12f, h, tex, WHITE);
  }
}

static void street_lamp(float x, float y, float z, float dx, float dz)
{
  tube(V3(x, y, z), V3(x, y + 4.7f, z), 0.09f, 0.05f, 6, T_METAL, V3(0.7f, 0.72f, 0.72f), false);
  deco(x - 0.16f, y, z - 0.16f, x + 0.16f, y + 0.5f, z + 0.16f, T_GREEN, WHITE);
  block(x - 0.12f, y, z - 0.12f, x + 0.12f, y + 4.6f, z + 0.12f);
  beam(V3(x, y + 4.6f, z), V3(x + dx * 0.9f, y + 4.85f, z + dz * 0.9f), 0.05f, 0.05f, T_METAL, V3(0.7f, 0.72f, 0.72f));
  float hx = x + dx * 1.1f, hz = z + dz * 1.1f, wx = 0.13f + 0.18f * fabsf(dx), wz = 0.13f + 0.18f * fabsf(dz);
  Box *head = deco(hx - wx, y + 4.78f, hz - wz, hx + wx, y + 4.94f, hz + wz, T_METAL, WHITE);
  head->tex[F_NY] = T_LAMP;
  lamp(hx, y + 4.7f, hz, SODIUM, 11.0f, 1, y);
}

static void wall_lamp(float x, float y, float z, int face, const float color[3], float radius)
{
  float dx = face == F_PX ? 1.0f : (face == F_NX ? -1.0f : 0.0f), dz = face == F_PZ ? 1.0f : (face == F_NZ ? -1.0f : 0.0f);
  deco(x - 0.12f - fabsf(dz) * 0.05f, y - 0.1f, z - 0.12f - fabsf(dx) * 0.05f, x + 0.12f + fabsf(dz) * 0.05f, y + 0.1f,
       z + 0.12f + fabsf(dx) * 0.05f, T_LAMP, WHITE);
  deco(x - 0.2f, y + 0.1f, z - 0.2f, x + 0.2f, y + 0.15f, z + 0.2f, T_RUSTDARK, WHITE);
  lamp(x + dx * 0.3f, y, z + dz * 0.3f, color, radius, 0, 0);
}

// Fluorescent tube under a ceiling at height y.
static void tube_lamp(float x, float y, float z, bool along_x, const float color[3])
{
  float hx = along_x ? 0.8f : 0.11f, hz = along_x ? 0.11f : 0.8f;
  deco(x - hx, y - 0.12f, z - hz, x + hx, y, z + hz, T_LAMP, WHITE)->tex[F_PY] = T_METAL;
  lamp(x, y - 0.3f, z, color, 9.0f, 0, 0);
}

static void hall_lamp(float x, float top, float z, float y, const float color[3])
{
  deco(x - 0.02f, y, z - 0.02f, x + 0.02f, top, z + 0.02f, T_BLACK, WHITE);
  tube(V3(x, y + 0.45f, z), V3(x, y, z), 0.12f, 0.62f, 8, T_GREEN, V3(0.8f, 0.85f, 0.8f), false);
  deco(x - 0.2f, y + 0.02f, z - 0.2f, x + 0.2f, y + 0.18f, z + 0.2f, T_LAMP, WHITE);
  lamp(x, y - 0.05f, z, color, 15.0f, 1, 0.0f);
}

static void cable(const float a[3], const float b[3], float sag)
{
  float p[3] = { a[0], a[1], a[2] };
  for (int i = 1; i <= 7; i++) {
    float t = (float)i / 7.0f;
    float q[3] = { lerpf(a[0], b[0], t), lerpf(a[1], b[1], t) - sag * 4.0f * t * (1.0f - t), lerpf(a[2], b[2], t) };
    beam(p, q, 0.035f, 0.035f, T_BLACK, WHITE);
    memcpy(p, q, sizeof p);
  }
}

static void barrel(float x, float y, float z, int tex)
{
  tube(V3(x, y, z), V3(x, y + 0.88f, z), 0.3f, 0.3f, 10, tex, WHITE, true);
  for (int i = 0; i < 3; i++)
    tube(V3(x, y + 0.04f + 0.38f * (float)i, z), V3(x, y + 0.09f + 0.38f * (float)i, z), 0.32f, 0.32f, 10, tex,
         V3(0.7f, 0.7f, 0.7f), true);
  block(x - 0.28f, y, z - 0.28f, x + 0.28f, y + 0.88f, z + 0.28f);
}

static void pallet(float x, float y, float z, float w, float d)
{
  for (int i = 0; i < 3; i++) {
    float zz = z - d / 2 + 0.08f + (d - 0.16f) * (float)i / 2.0f;
    deco(x - w / 2, y, zz - 0.06f, x + w / 2, y + 0.1f, zz + 0.06f, T_WOOD, V3(0.8f, 0.8f, 0.8f));
  }
  bx(x - w / 2, y + 0.1f, z - d / 2, x + w / 2, y + 0.16f, z + d / 2, T_WOOD);
}

static void bench(float x, float y, float z, bool along_x)
{
  float hx = along_x ? 0.9f : 0.22f, hz = along_x ? 0.22f : 0.9f;
  for (int i = -1; i <= 1; i += 2) {
    float ox = along_x ? 0.7f * (float)i : 0.0f, oz = along_x ? 0.0f : 0.7f * (float)i;
    deco(x + ox - 0.1f, y, z + oz - 0.1f, x + ox + 0.1f, y + 0.4f, z + oz + 0.1f, T_CONCRETE2, WHITE);
  }
  bx(x - hx, y + 0.4f, z - hz, x + hx, y + 0.48f, z + hz, T_WOOD);
}

static void bin(float x, float y, float z)
{
  tube(V3(x, y + 0.05f, z), V3(x, y + 0.65f, z), 0.17f, 0.24f, 8, T_GREEN, WHITE, false);
  tube(V3(x, y, z), V3(x, y + 0.06f, z), 0.24f, 0.24f, 8, T_CONCRETE2, WHITE, true);
  block(x - 0.2f, y, z - 0.2f, x + 0.2f, y + 0.65f, z + 0.2f);
}

static void crates(float x, float y, float z, int n)
{
  for (int i = 0; i < n; i++)
    bx(x - 0.3f, y + 0.36f * (float)i, z - 0.42f, x + 0.3f, y + 0.36f * (float)(i + 1), z + 0.42f, T_BEER)->seed = (uint8_t)i;
}

static void tree(float x, float y, float z, float h, int seed)
{
  float lean = ((float)(hash2(seed, 1, 5) % 100) - 50.0f) * 0.006f;
  tube(V3(x, y, z), V3(x + lean, y + h * 0.55f, z), 0.15f, 0.07f, 6, T_RUSTDARK, V3(0.85f, 0.9f, 0.9f), false);
  tube(V3(x, y, z), V3(x + lean * 0.1f, y + 0.9f, z), 0.17f, 0.15f, 6, T_PLASTER, V3(1.1f, 1.15f, 1.3f), false); // whitewash
  for (int i = 0; i < 3; i++) {
    float a = (float)i * 1.047f + (float)seed;
    decal(V3(x + lean, y + h * 0.72f, z), V3(cosf(a), 0, sinf(a)), V3(0, 1, 0), h * 0.75f, h * 0.68f, T_BRANCH, WHITE, 1);
  }
  block(x - 0.14f, y, z - 0.14f, x + 0.14f, y + 2.5f, z + 0.14f);
}

static void grass(float x, float y, float z, float w, int seed)
{
  float a = (float)(hash2(seed, 3, 7) % 180) * 0.0349f;
  for (int i = 0; i < 2; i++)
    decal(V3(x, y + 0.24f, z), V3(cosf(a + (float)i * 1.4f), 0, sinf(a + (float)i * 1.4f)), V3(0, 1, 0), w, 0.5f, T_GRASS,
          WHITE, 1);
}

static void car(float x, float y, float z, float yaw, float r, float g, float b)
{
  float c = cosf(yaw), s = sinf(yaw);
  const float t[3] = { r, g, b };
#define AT(px, py, pz) V3(x + (px) * c - (pz) * s, y + (py), z + (px) * s + (pz) * c)
  static const float low[8][3] = { { -0.80f, 0.32f, -2.0f }, { 0.80f, 0.32f, -2.0f }, { -0.80f, 0.86f, -1.96f }, { 0.80f, 0.86f, -1.96f },
                                   { -0.80f, 0.32f, 2.0f }, { 0.80f, 0.32f, 2.0f }, { -0.80f, 0.92f, 1.95f }, { 0.80f, 0.92f, 1.95f } };
  static const float cab[8][3] = { { -0.76f, 0.88f, -1.02f }, { 0.76f, 0.88f, -1.02f }, { -0.62f, 1.40f, -0.42f }, { 0.62f, 1.40f, -0.42f },
                                   { -0.76f, 0.90f, 1.42f }, { 0.76f, 0.90f, 1.42f }, { -0.62f, 1.40f, 0.92f }, { 0.62f, 1.40f, 0.92f } };
  float p[8][3], q[8][3];
  for (int i = 0; i < 8; i++) {
    memcpy(p[i], AT(low[i][0], low[i][1], low[i][2]), sizeof p[i]);
    memcpy(q[i], AT(cab[i][0], cab[i][1], cab[i][2]), sizeof q[i]);
  }
  hexa(p, (const int[6]){ T_CAR, T_CAR, T_CAR, T_BLACK, T_CAR, T_CAR }, t, true);
  hexa(q, (const int[6]){ T_CARGLASS, T_CARGLASS, T_CAR, T_BLACK, T_CARGLASS, T_CARGLASS }, WHITE, true);
  for (int i = 0; i < 4; i++) {
    float sx = i & 1 ? 0.82f : -0.82f, sz = i & 2 ? 1.28f : -1.28f;
    tube(AT(sx - (i & 1 ? 0.18f : -0.18f), 0.31f, sz), AT(sx, 0.31f, sz), 0.31f, 0.31f, 10, T_TYRE, WHITE, true);
  }
  for (int e = -1; e <= 1; e += 2) {
    beam(AT(-0.82f, 0.45f, 2.04f * (float)e), AT(0.82f, 0.45f, 2.04f * (float)e), 0.08f, 0.14f, T_METAL, WHITE);
    for (int k = -1; k <= 1; k += 2)
      beam(AT(0.48f * (float)k, 0.68f, 1.98f * (float)e), AT(0.74f * (float)k, 0.68f, 1.98f * (float)e), 0.06f, 0.15f,
           e < 0 ? T_CARGLASS : T_RED, V3(2, 2, 2));
  }
#undef AT
  float ex = fabsf(c) * 0.82f + fabsf(s) * 2.0f, ez = fabsf(s) * 0.82f + fabsf(c) * 2.0f;
  block(x - ex, y, z - ez, x + ex, y + 0.9f, z + ez);
  block(x - ex * 0.7f, y, z - ez * 0.55f, x + ex * 0.7f, y + 1.4f, z + ez * 0.55f);
}

static void antenna(float x, float y, float z, float h)
{
  beam(V3(x, y, z), V3(x, y + h, z), 0.05f, 0.05f, T_METAL, WHITE);
  for (int i = 0; i < 4; i++) {
    float w = 0.9f - 0.16f * (float)i, yy = y + h - 0.25f * (float)i;
    beam(V3(x - w, yy, z), V3(x + w, yy, z), 0.03f, 0.03f, T_METAL, WHITE);
  }
}

static void dish(float x, float y, float z, int face)
{
  float d = face == F_NX || face == F_NZ ? -1.0f : 1.0f;
  float ax = face / 2 == 0 ? d : 0.0f, az = face / 2 == 2 ? d : 0.0f;
  tube(V3(x + ax * 0.3f, y, z + az * 0.3f), V3(x + ax * 0.42f, y + 0.06f, z + az * 0.42f), 0.12f, 0.38f, 9, T_TOILET, WHITE, false);
  beam(V3(x, y - 0.1f, z), V3(x + ax * 0.32f, y, z + az * 0.32f), 0.04f, 0.04f, T_METAL, WHITE);
}

static void vent(float x, float y, float z)
{
  bx(x - 0.55f, y, z - 0.55f, x + 0.55f, y + 1.1f, z + 0.55f, T_BRICK);
  deco(x - 0.7f, y + 1.3f, z - 0.7f, x + 0.7f, y + 1.38f, z + 0.7f, T_RUST, WHITE);
  for (int i = 0; i < 4; i++)
    deco(x + (i & 1 ? 0.45f : -0.52f), y + 1.1f, z + (i & 2 ? 0.45f : -0.52f), x + (i & 1 ? 0.52f : -0.45f), y + 1.3f,
         z + (i & 2 ? 0.52f : -0.45f), T_RUSTDARK, WHITE);
}

// Balcony on a facade: face, centre along the wall, floor height.
static void balcony(const Box *b, int face, float mid, float w, float y, int look)
{
  float d = 1.05f, sgn = face % 2 ? -1.0f : 1.0f;
  float wall = face % 2 ? b->min[face / 2] : b->max[face / 2];
  bool x_wall = face / 2 == 0;
  float a = wall, o = wall + sgn * d, l = mid - w / 2 + 0.08f, r = mid + w / 2 - 0.08f;
  static const int fronts[4] = { T_BALC_BLUE, T_BALC_GREEN, T_BALC_RUST, T_SHEET };
  int front = fronts[look % 4];
#define BB(a0, y0, u0, a1, y1, u1, t) (x_wall ? bx(a0, y0, u0, a1, y1, u1, t) : bx(u0, y0, a0, u1, y1, a1, t))
  BB(a, y - 0.14f, l, o, y, r, T_CONCRETE2);
  BB(o - sgn * 0.06f, y, l, o, y + 1.05f, r, front);
  BB(a, y, l, o, y + 1.05f, l + 0.06f, front);
  BB(a, y, r - 0.06f, o, y + 1.05f, r, front);
#undef BB
  if (look % 5 == 1) { // glazed in
    Box *g = x_wall ? bx(a, y + 1.05f, l, o - sgn * 0.02f, y + 2.6f, r, T_GLAZED) : bx(l, y + 1.05f, a, r, y + 2.6f, o - sgn * 0.02f, T_GLAZED);
    faces(g, look % 3 ? T_GLAZED : T_GLAZED_LIT, T_RUST, T_CONCRETE2);
  } else if (look % 5 == 3) { // washing on a line
    float c = o + sgn * 0.12f;
    float p[3] = { x_wall ? c : mid, y + 0.62f, x_wall ? mid : c }, right[3] = { x_wall ? 0 : 1, 0, x_wall ? 1 : 0 };
    decal(p, right, V3(0, 1, 0), w * 0.7f, 0.95f, T_LAUNDRY, WHITE, 1);
  } else if (look % 11 == 5) {
    if (x_wall)
      wall_decal(o, y + 0.5f, mid, face, 1.5f, 1.1f, T_CARPET, WHITE, 1);
    else
      wall_decal(mid, y + 0.5f, o, face, 1.5f, 1.1f, T_CARPET, WHITE, 1);
  }
}

// Balconies wherever M_PANEL painted a balcony door, between two heights.
static void balconies(const Box *b, int face, float y0, float y1, float u0, float u1)
{
  int ua = face / 2 == 0 ? 2 : 0;
  float su = b->max[ua] - b->min[ua], sv = b->max[1] - b->min[1];
  int nu = (int)(su / 3.0f + 0.5f), nv = (int)(sv / 3.0f + 0.5f);
  bool flip = face == F_PX || face == F_NZ; // u runs the other way on these
  for (int iu = 0; iu < nu; iu++) {
    if (column_kind(b, face, iu) != COL_BALCONY)
      continue;
    int at = flip ? nu - 1 - iu : iu;
    float mid = b->min[ua] + su * ((float)at + 0.5f) / (float)nu;
    if (mid < u0 || mid > u1)
      continue;
    for (int iv = 0; iv < nv; iv++) {
      float y = b->min[1] + sv * (float)iv / (float)nv;
      if (y > y0 && y < y1 && (hash2(iu, iv, b->seed) % 9 || face == F_PZ))
        balcony(b, face, mid, su / (float)nu, y + 0.12f, (int)hash2(iu * 5, iv * 3, b->seed + face));
    }
  }
}

static Box *tower(float x0, float z0, float x1, float z1, float y0, float y1, int mat, float r, float g, float b)
{
  Box *t = bx(x0, y0, z0, x1, y1, z1, mat);
  faces(t, mat, T_ROOF, T_CONCRETE2);
  tint(t, r, g, b);
  t->seed = (uint8_t)(hash2((int)x0, (int)z0, 3) | 1);
  return t;
}

static void parapet(float x0, float z0, float x1, float z1, float y)
{
  Box *p = bx(x0, y, z0, x1, y + 0.75f, z1, T_PARAPET);
  p->tex[F_PY] = T_METAL;
}

// Two-storey khrushchevka: entrances on one side, flat felt roof.
static void house(float cx, float cz, float w, float d, int front, float r, float g, float b)
{
  Box *h = tower(cx - w / 2, cz - d / 2, cx + w / 2, cz + d / 2, 0, 6.0f, M_KHRUSH, r, g, b);
  bx(cx - w / 2 - 0.25f, 6.0f, cz - d / 2 - 0.25f, cx + w / 2 + 0.25f, 6.25f, cz + d / 2 + 0.25f, T_CONCRETE2)->tex[F_PY] = T_ROOF;
  deco(cx - w / 2 - 0.06f, 0, cz - d / 2 - 0.06f, cx + w / 2 + 0.06f, 0.5f, cz + d / 2 + 0.06f, T_GRIME, WHITE);
  vent(cx - w * 0.3f, 6.25f, cz);
  antenna(cx + w * 0.28f, 6.25f, cz, 2.6f);
  int n = (int)(w / 3.0f + 0.5f);
  float pw = w / (float)n, z = front == F_PZ ? h->max[2] : h->min[2], s = front == F_PZ ? 1.0f : -1.0f;
  for (int i = 0; i < n; i++) {
    int at = front == F_NZ ? n - 1 - i : i;
    float mid = cx - w / 2 + pw * ((float)at + 0.5f);
    if (i % 4 == 1) { // canopy, step, light and a bench for the grandmothers
      bx(mid - 1.2f, 2.55f, z, mid + 1.2f, 2.68f, z + s * 1.5f, T_CONCRETE2);
      for (int e = -1; e <= 1; e += 2)
        deco(mid + 1.05f * (float)e - 0.05f, 0, z + s * 1.36f, mid + 1.05f * (float)e + 0.05f, 2.55f, z + s * 1.46f, T_METAL, WHITE);
      bx(mid - 1.1f, 0, z, mid + 1.1f, 0.14f, z + s * 1.3f, T_CONCRETE2);
      wall_lamp(mid, 2.4f, z + s * 0.15f, front, SODIUM, 6.0f);
      bench(mid + 2.4f, 0, z + s * 0.9f, true);
    } else if (hash2(i, (int)cx, 9) % 3) {
      balcony(h, front, mid, pw, 3.1f, (int)hash2(i, (int)cz, 11));
    }
  }
}

// Board on two posts, readable from the side `face` looks to.
static void way_board(float x, float y, float z, int face, float w, float h, int tex)
{
  bool zf = face / 2 == 2;
  for (int e = -1; e <= 1; e += 2) {
    float px = x + (zf ? (w / 2 - 0.1f) * (float)e : 0.0f), pz = z + (zf ? 0.0f : (w / 2 - 0.1f) * (float)e);
    float back = face % 2 ? 0.1f : -0.1f;
    deco(px - 0.05f + (zf ? 0 : back), y, pz - 0.05f + (zf ? back : 0), px + 0.05f + (zf ? 0 : back), y + 2.6f + h, pz + 0.05f + (zf ? back : 0), T_METAL, WHITE);
  }
  Box *b = zf ? deco(x - w / 2, y + 2.5f, z - 0.06f, x + w / 2, y + 2.5f + h, z + 0.06f, T_METAL, WHITE)
              : deco(x - 0.06f, y + 2.5f, z - w / 2, x + 0.06f, y + 2.5f + h, z + w / 2, T_METAL, WHITE);
  b->tex[face] = (uint16_t)tex;
}

// Shop sign: a light box hung on a wall; the art goes on one face only.
static void sign(float x0, float y0, float z0, float x1, float y1, float z1, int tex, int front)
{
  Box *b = deco(x0, y0, z0, x1, y1, z1, T_BLACK, WHITE);
  b->tex[front] = (uint16_t)tex;
}

// ---------------------------------------------------------------------------
// Zones
// ---------------------------------------------------------------------------
static void build_hall(void)
{
  Box *fl = bx(-34, -1, -46, 34, 0, 28, T_TILEFLOOR);
  fl->fine = 2;
  fl->skip = 1 << F_NY;
  bx(-34, 16, -46, 34, 17, 28, T_CONCRETE_D)->fine = 1;
  Box *w = bx(-35, 0, -47, -34, 17, 28, T_CONCRETE_D);
  w->skip = 1 << F_NX;
  w = bx(34, 0, -47, 35, 17, 28, T_CONCRETE_D);
  w->skip = 1 << F_PX;
  w = bx(-34, 0, 27, 34, 16, 28, T_CONCRETE_D);
  w->skip = 1 << F_PZ;
  // North wall with the way out, x[-3,3] y[0,9]; its far side is a facade.
  Box *n1 = bx(-34, 0, -47, -3, 16, -46, T_CONCRETE_D), *n2 = bx(3, 0, -47, 34, 16, -46, T_CONCRETE_D);
  Box *n3 = bx(-3, 9, -47, 3, 16, -46, T_CONCRETE_D);
  n1->tex[F_NZ] = n2->tex[F_NZ] = M_PANEL;
  n3->tex[F_NZ] = T_BLANK;
  Box *above = tower(-35, -47, 35, -30, 17, 47, M_PANEL, 0.98f, 0.97f, 0.92f);
  above->skip = 1 << F_NY;
  // Oil-painted lower walls, like in any Soviet basement.
  for (int i = 0; i < 2; i++) {
    float x = i ? 33.94f : -34.0f;
    deco(x, 0, -46, x + 0.06f, 3, 27, T_WALLINT, WHITE);
  }
  deco(-34, 0, 26.94f, 34, 3, 27, T_WALLINT, WHITE);
  deco(-34, 0, -46, -3.4f, 3, -45.94f, T_WALLINT, WHITE);
  deco(3.4f, 0, -46, 34, 3, -45.94f, T_WALLINT, WHITE);
  // Columns: plinth, hazard band, capital.
  for (int xi = 0; xi < 4; xi++)
    for (int zi = 0; zi < 4; zi++) {
      float cx = -24.0f + (float)xi * 16.0f, cz = -36.0f + (float)zi * 18.0f;
      if (zi == 3 && (xi == 1 || xi == 2))
        continue;
      bx(cx - 1.1f, 0, cz - 1.1f, cx + 1.1f, 16, cz + 1.1f, T_CONCRETE_D);
      bx(cx - 1.35f, 0, cz - 1.35f, cx + 1.35f, 0.35f, cz + 1.35f, T_CONCRETE2);
      deco(cx - 1.14f, 0.35f, cz - 1.14f, cx + 1.14f, 1.45f, cz + 1.14f, T_HAZARD, V3(0.85f, 0.85f, 0.85f));
      bx(cx - 1.7f, 14.2f, cz - 1.7f, cx + 1.7f, 14.8f, cz + 1.7f, T_CONCRETE2);
      bx(cx - 1.4f, 13.6f, cz - 1.4f, cx + 1.4f, 14.2f, cz + 1.4f, T_CONCRETE2);
      wall_text(cx, 2.6f, cz + 1.1f, F_PZ, 1.0f, (const char *[]){ "А", "Б", "В", "Г" }[xi], V3(1.4f, 1.3f, 1.1f));
    }
  for (int i = 0; i < 4; i++) // cross beams on the columns
    bx(-34, 14.8f, -37 + 18.0f * (float)i, 34, 16, -35 + 18.0f * (float)i, T_CONCRETE_D);
  for (int i = 0; i < 9; i++)
    bx(-33.0f + 8.25f * (float)i - 0.25f, 15.3f, -46, -33.0f + 8.25f * (float)i + 0.25f, 16, 27, T_CONCRETE2)->skip = 1 << F_PY;

  house(-16, -14, 16, 7, F_PZ, 1.0f, 0.96f, 0.86f);
  house(17, -26, 18, 8, F_PZ, 0.92f, 0.98f, 1.02f);
  house(-18, 8, 14, 7, F_PZ, 0.98f, 0.92f, 0.86f);
  house(18, 9, 12, 7, F_PZ, 0.95f, 1.0f, 0.92f);
  house(-21, -34, 12, 7, F_PZ, 0.94f, 0.94f, 0.98f);

  // A line of lamps and painted arrows leads from the start to the way out.
  for (int i = 0; i < 5; i++)
    hall_lamp(0, 14.8f, 15.0f - 12.0f * (float)i, 8.2f, SODIUM);
  lamps[lamp_count - 2].flicker = 1;
  hall_lamp(-17, 14.8f, -2, 9, V3(0.55f, 0.42f, 0.24f));
  hall_lamp(17, 14.8f, -8, 9, V3(0.55f, 0.42f, 0.24f));
  hall_lamp(-16, 14.8f, 18, 9, V3(0.55f, 0.42f, 0.24f));
  for (int i = 0; i < 5; i++)
    floor_decal(0, 0, 11.0f - 11.0f * (float)i, 0, 1.5f, 2.6f, T_ARROW, YELLOW, 0.85f);
  floor_decal(-3.4f, 0, -8, 0, 5, 4, T_PUDDLE, WHITE, 1);
  floor_decal(4.6f, 0, 6, 1, 4, 5, T_PUDDLE, WHITE, 1);
  for (int i = 0; i < 9; i++)
    floor_decal((float)hash2(i, 1, 61) * 0.2f - 25.0f, 0, (float)hash2(i, 2, 61) * 0.24f - 40.0f, (float)i, 3, 3,
                i % 2 ? T_STAIN : T_CRACK, WHITE, 1);

  // Way out: green light box, portal, stairs with rails.
  Box *ex = deco(-1.9f, 9.7f, -46.0f, 1.9f, 10.8f, -45.8f, T_GREEN, WHITE);
  ex->tint[0] = 0.7f;
  wall_text(-0.4f, 10.25f, -45.8f, F_PZ, 0.85f, "ВЫХОД", V3(2.6f, 3.0f, 2.6f));
  decal(V3(1.45f, 10.25f, -45.76f), V3(1, 0, 0), V3(0, 1, 0), 0.6f, 0.75f, T_ARROW, V3(2.6f, 3.0f, 2.6f), 1);
  lamp(0, 9.6f, -45.0f, V3(0.25f, 0.95f, 0.45f), 9.0f, 0, 0);
  bx(-3.5f, 0, -46.0f, -3, 9.5f, -45.6f, T_YELLOW);
  bx(3, 0, -46.0f, 3.5f, 9.5f, -45.6f, T_YELLOW);
  bx(-3.5f, 9, -46.0f, 3.5f, 9.5f, -45.6f, T_YELLOW);
  stairs(2, 0, 4.4f, -36, 0, -47, 4.5f, ST_CONCRETE);
  Box *under = bx(-2.0f, 0, -47, 2.0f, 2.4f, -42.0f, T_CONCRETE_D);
  under->tint[0] = 0.8f;
  rail(-2.25f, 0.2f, -36.3f, -2.25f, 4.5f, -47, T_RUST);
  rail(2.25f, 0.2f, -36.3f, 2.25f, 4.5f, -47, T_RUST);

  // Fire board with the first extinguisher.
  bx(6.86f, 0.9f, -18.9f, 6.92f, 2.5f, -17.1f, T_FIREBOARD);
  wall_lamp(6.8f, 2.9f, -18, F_NX, REDLIT, 6.0f);
  pickup(6.0f, 1.0f, -18, ITEM_EXTINGUISHER);

  // Kiosk, cars, garages, rubbish: people live here.
  Box *k = bx(-8.6f, 0, -5.4f, -5.8f, 2.7f, -2.6f, T_SHEETBLUE);
  k->tex[F_PY] = T_RUST;
  deco(-5.82f, 1.0f, -5.1f, -5.76f, 2.3f, -2.9f, T_SHOPGLASS2, WHITE);
  bx(-5.8f, 2.55f, -5.6f, -4.9f, 2.65f, -2.4f, T_REDWHITE);
  Box *kt = deco(-8.4f, 2.7f, -5.2f, -5.9f, 3.4f, -2.8f, T_RED, WHITE);
  (void)kt;
  wall_text(-5.9f, 3.05f, -4, F_PX, 0.6f, "ПИВО", V3(2.4f, 2.2f, 1.7f));
  lamp(-5.0f, 1.8f, -4, SHOP, 6.0f, 0, 0);
  crates(-5.4f, 0, -1.9f, 4);
  crates(-6.2f, 0, -1.9f, 2);
  car(9.5f, 0, -4.5f, 0.15f, 1.15f, 0.62f, 0.45f);
  car(-9.5f, 0, 14.5f, 1.68f, 0.85f, 1.05f, 1.15f);
  for (int i = 0; i < 3; i++) {
    float z = -8.0f + 3.6f * (float)i;
    Box *g = bx(28.0f, 0, z, 34, 2.5f, z + 3.3f, T_RUST);
    g->tex[F_NX] = T_SHUTTER;
    deco(27.9f, 2.5f, z - 0.1f, 34, 2.62f, z + 3.4f, T_RUSTDARK, WHITE);
  }
  wall_text(28, 1.9f, -2.7f, F_NX, 0.55f, "СПАРТАК", V3(1.5f, 0.3f, 0.25f));
  barrel(-3.9f, 0, 21.0f, T_BLUE);
  barrel(-4.6f, 0, 21.5f, T_RUST);
  barrel(-4.1f, 0, 22.2f, T_YELLOW);
  pallet(4.4f, 0, 21.0f, 1.3f, 1.1f);
  bx(3.95f, 0.16f, 20.6f, 4.75f, 0.86f, 21.3f, T_CARDBOARD);
  bench(5.6f, 0, 15.5f, false);
  bin(5.6f, 0, 14.1f);
  // Insulated pipes along the walls and one duct across the hall.
  for (int i = 0; i < 2; i++) {
    float x = i ? 33.2f : -33.2f;
    tube(V3(x, 10.6f, -46), V3(x, 10.6f, 27), 0.42f, 0.42f, 8, T_PIPEWRAP, WHITE, false);
    tube(V3(x, 9.5f, -46), V3(x, 9.5f, 27), 0.24f, 0.24f, 6, T_RUST, WHITE, false);
  }
  tube(V3(-33, 13.0f, -9), V3(33, 13.0f, -9), 0.6f, 0.6f, 10, T_PIPEWRAP, V3(0.9f, 0.9f, 0.9f), false);
  tube(V3(-33, 12.7f, 10), V3(33, 12.7f, 10), 0.3f, 0.3f, 8, T_RUST, WHITE, false);
  cable(V3(-8, 6.4f, -13), V3(8, 6.4f, -24), 1.1f);
  cable(V3(-11, 6.4f, 8), V3(12, 6.4f, 9), 1.4f);
  checkpoint(0, 0, 20, 0.0f); // 0 start
}

static void build_bridge(void)
{
  // Roof under the first half of the bridge; beyond it there is no bottom.
  Box *mass = bx(-11, -30, -70, 11, 3.6f, -47, M_PANEL);
  faces(mass, M_PANEL, T_ROOF, T_BLACK);
  vent(-6.5f, 3.6f, -53);
  vent(7.0f, 3.6f, -60);
  vent(-7.5f, 3.6f, -65);
  antenna(5.5f, 3.6f, -51, 3.4f);
  antenna(-5.0f, 3.6f, -59, 2.8f);
  bx(4.6f, 3.6f, -67.5f, 6.0f, 4.3f, -65.8f, T_CARDBOARD);
  parapet(-11, -70, 11, -69.6f, 3.6f);
  // Twelve-storey blocks make a canyon of the bridge.
  Box *w = tower(-34, -84, -11, -47.5f, -25, 35, M_PANEL, 1.0f, 0.97f, 0.90f);
  Box *e = tower(11, -77, 34, -47.5f, -25, 32, M_PANEL2, 0.92f, 0.98f, 1.03f);
  e->tex[F_PX] = e->tex[F_NX] = e->tex[F_PZ] = e->tex[F_NZ] = M_PANEL;
  balconies(w, F_PX, -8, 24, -83, -48);
  balconies(e, F_NX, -8, 24, -76, -48);

  Box *deck = bx(-2.4f, 4.1f, -79, 2.4f, 4.5f, -46.5f, T_CONCRETE_L);
  deck->tex[F_PY] = T_ASPHALT;
  deck->fine = 2;
  for (int s = -1; s <= 1; s += 2) {
    bx(2.4f * (float)s - 0.18f, 3.5f, -79, 2.4f * (float)s + 0.18f, 4.62f, -46.5f, T_CONCRETE2); // girders, kerb
  }
  for (int i = 0; i < 2; i++) {
    float z = -73.0f - 0.0f - 4.0f * (float)i;
    bx(-1.7f, -25, z - 0.6f, 1.7f, 3.5f, z + 0.6f, T_CONCRETE_D);
    bx(-2.5f, 3.0f, z - 0.8f, 2.5f, 3.5f, z + 0.8f, T_CONCRETE2);
  }
  rail(-2.35f, 4.62f, -47.2f, -2.35f, 4.62f, -66.5f, T_RUST);
  rail(-2.35f, 4.62f, -70.5f, -2.35f, 4.62f, -79, T_RUST);
  rail(2.35f, 4.62f, -47.2f, 2.35f, 4.62f, -79, T_RUST);
  // The gap in the left rail: bent bar, warning tape.
  beam(V3(-2.35f, 5.6f, -66.5f), V3(-2.9f, 4.9f, -67.8f), 0.07f, 0.06f, T_RUST, WHITE);
  beam(V3(-2.35f, 5.55f, -66.6f), V3(-2.35f, 5.45f, -70.4f), 0.01f, 0.09f, T_REDWHITE, WHITE);
  street_lamp(-2.15f, 4.62f, -53, 1, 0);
  street_lamp(2.15f, 4.62f, -63, -1, 0);
  street_lamp(-2.15f, 4.62f, -74, 1, 0);
  for (int i = 0; i < 3; i++)
    floor_decal(0, 4.5f, -52.0f - 10.0f * (float)i, 0, 1.3f, 2.4f, T_ARROW, YELLOW, 0.8f);
  floor_decal(0.8f, 4.5f, -58, 0.4f, 3, 3, T_CRACK, WHITE, 1);
  floor_decal(-0.6f, 4.5f, -68, 1.4f, 3, 4, T_PUDDLE, WHITE, 1);
  // Heating main: follows the bridge, climbs over it in a gate.
  for (int i = 0; i < 2; i++) {
    float o = 0.75f * (float)i, z = -57.5f - o, y = 9.2f - 0.0f;
    tube(V3(-5.2f - o, 4.6f, -47), V3(-5.2f - o, 4.6f, z), 0.3f, 0.3f, 8, T_PIPEWRAP, WHITE, false);
    tube(V3(-5.2f - o, 4.6f, z), V3(-5.2f - o, y, z), 0.3f, 0.3f, 8, T_PIPEWRAP, WHITE, true);
    tube(V3(-5.2f - o, y, z), V3(5.2f, y, z), 0.3f, 0.3f, 8, T_PIPEWRAP, WHITE, true);
    tube(V3(5.2f, y, z), V3(5.2f, 3.6f, z), 0.3f, 0.3f, 8, T_PIPEWRAP, WHITE, true);
  }
  deco(-6.3f, 3.6f, -58.7f, -6.1f, 8.9f, -57.1f, T_RUST, WHITE);
  deco(4.7f, 3.6f, -58.7f, 4.9f, 8.9f, -57.1f, T_RUST, WHITE);
  cable(V3(-11, 14, -56), V3(11, 15, -60), 1.8f);
  cable(V3(-11, 17, -69), V3(11, 16, -66), 2.2f);
  cable(V3(-11, 11.5f, -76), V3(11, 12, -73), 1.4f);
  decal(V3(-4.5f, 13.4f, -57.2f), V3(0.98f, 0, -0.18f), V3(0, 1, 0), 3.6f, 1.2f, T_LAUNDRY, WHITE, 1);
}

static void build_magnit(void)
{
  Box *t = bx(-9, 4.0f, -94, 13, 4.5f, -79, T_CONCRETE_L);
  t->tex[F_PY] = T_PAVING;
  t->fine = 2;
  bx(-7, -25, -93, 11, 4.0f, -80.5f, M_PANEL)->seed = 41;
  // Shop on the ground floor of a tower block.
  Box *m = tower(3, -94, 13, -84, 9, 33, M_PANEL, 1.0f, 0.95f, 0.88f);
  balconies(m, F_PZ, 9.5f, 24, 3, 13);
  Box *shop = bx(3, 4.5f, -94, 13, 9, -84, T_MOSAIC);
  shop->tex[F_PZ] = T_PLASTER;
  bx(2.8f, 8.95f, -94.2f, 13.2f, 9.2f, -83.7f, T_CONCRETE2);
  sign(3.6f, 7.0f, -83.95f, 11.6f, 9.0f, -83.6f, T_MAGNIT, F_PZ);
  for (int i = 0; i < 2; i++) {
    float x = 3.5f + 5.3f * (float)i;
    deco(x, 4.95f, -84.0f, x + 3.2f, 6.75f, -83.9f, T_SHOPGLASS, WHITE);
    bx(x - 0.1f, 4.5f, -84.0f, x + 3.3f, 4.95f, -83.7f, T_BRICK);
  }
  deco(6.85f, 4.5f, -84.0f, 8.65f, 6.85f, -83.86f, T_SHOPDOOR, WHITE);
  bx(6.6f, 4.5f, -84.0f, 8.9f, 4.62f, -83.0f, T_GRATE);
  // Red awning on brackets.
  static const float aw[8][3] = { { 3.3f, 6.72f, -84.0f }, { 12.3f, 6.72f, -84.0f }, { 3.3f, 7.0f, -84.0f }, { 12.3f, 7.0f, -84.0f },
                                  { 3.3f, 6.45f, -82.5f }, { 12.3f, 6.45f, -82.5f }, { 3.3f, 6.52f, -82.5f }, { 12.3f, 6.52f, -82.5f } };
  hexa(aw, (const int[6]){ T_RED, T_RED, T_REDWHITE, T_RED, T_REDWHITE, T_RED }, WHITE, true);
  lamp(5.0f, 6.2f, -82.9f, SHOP, 7.5f, 0, 0);
  lamp(10.4f, 6.2f, -82.9f, SHOP, 7.5f, 0, 0);
  lamp(7.7f, 9.6f, -82.4f, REDLIT, 7.0f, 0, 0);
  wall_decal(12.55f, 5.9f, -84.0f, F_PZ, 0.75f, 0.95f, T_POSTER1, WHITE, 1);
  wall_decal(3.0f, 6.2f, -87.0f, F_NX, 1.1f, 1.4f, T_POSTER2, WHITE, 1);
  wall_decal(3.0f, 6.0f, -89.0f, F_NX, 1.0f, 1.2f, T_POSTER3, WHITE, 1);
  wall_text(3.0f, 7.9f, -89.0f, F_NX, 0.9f, "К АРКЕ", V3(1.5f, 0.28f, 0.22f));
  decal(V3(2.975f, 7.9f, -91.9f), V3(0, 1, 0), V3(0, 0, -1), 0.8f, 1.2f, T_ARROW, V3(1.5f, 0.28f, 0.22f), 1);

  // Terrace furniture.
  crates(10.9f, 4.5f, -82.4f, 5);
  crates(11.6f, 4.5f, -82.4f, 3);
  crates(11.6f, 4.5f, -81.4f, 2);
  bin(6.0f, 4.5f, -82.4f);
  bench(-7.8f, 4.5f, -85, false);
  bin(-7.8f, 4.5f, -83.4f);
  bx(-8.6f, 4.5f, -92.8f, -5.4f, 4.95f, -89.6f, T_CONCRETE2)->tex[F_PY] = T_GROUND; // flower bed
  tree(-7.0f, 4.95f, -91.2f, 5.6f, 3);
  grass(-7.9f, 4.95f, -90.2f, 1.2f, 1);
  grass(-6.2f, 4.95f, -92.2f, 1.2f, 2);
  pallet(-5.6f, 4.5f, -86.6f, 1.2f, 1.2f);
  bx(-6.1f, 4.66f, -87.1f, -5.1f, 5.3f, -86.1f, T_CARDBOARD);
  pickup(-5.6f, 5.95f, -86.6f, ITEM_CROWBAR);
  street_lamp(-8.4f, 4.5f, -87.6f, 1, 0);
  street_lamp(12.4f, 4.5f, -79.6f, -1, 0);
  rail(-8.9f, 4.5f, -79, -8.9f, 4.5f, -94, T_RUST);
  rail(-8.9f, 4.5f, -79.1f, -2.4f, 4.5f, -79.1f, T_RUST);
  rail(2.4f, 4.5f, -79.1f, 12.9f, 4.5f, -79.1f, T_RUST);
  rail(12.9f, 4.5f, -79.1f, 12.9f, 4.5f, -84, T_RUST);
  rail(-8.9f, 4.5f, -93.9f, -4.8f, 4.5f, -93.9f, T_RUST);
  rail(-0.2f, 4.5f, -93.9f, 3.0f, 4.5f, -93.9f, T_RUST);
  // Painted lane: across the terrace, past the shop, to the stairs.
  floor_decal(-0.9f, 4.5f, -82.5f, -0.35f, 1.4f, 2.4f, T_ARROW, YELLOW, 0.9f);
  floor_decal(-2.3f, 4.5f, -86.8f, -0.15f, 1.4f, 2.4f, T_ARROW, YELLOW, 0.9f);
  floor_decal(-2.5f, 4.5f, -91.2f, 0, 1.4f, 2.4f, T_ARROW, YELLOW, 0.9f);
  floor_decal(0.5f, 4.5f, -90.0f, 2, 3, 4, T_PUDDLE, WHITE, 1);
  checkpoint(-2.0f, 4.5f, -84.5f, 0.0f); // 1 Magnit terrace, faces the stairs
}

// The part that used to confuse: from Magnit to Krasnoe & Beloe. Up the lit
// stairs, right along the gallery, straight through the arch; the red sign is
// in view from the landing on.
static void build_way(void)
{
  // Gate over the foot of the stairs.
  sign(-5.0f, 8.6f, -93.92f, 0.0f, 9.85f, -93.72f, T_KBWAY, F_PZ);
  for (int e = 0; e < 2; e++) {
    bx(e ? -0.12f : -5.0f, 4.5f, -93.95f, e ? 0.12f : -4.76f, 8.6f, -93.71f, T_YELLOW);
  }
  lamp(-2.5f, 8.3f, -93.2f, REDLIT, 5.0f, 0, 0);
  lamp(-2.5f, 8.2f, -92.6f, SODIUM, 7.0f, 0, 0);

  stairs(2, -2.5f, 4.0f, -94, 4.5f, -106, 10.5f, ST_CONCRETE);
  rail(-4.45f, 4.7f, -94.2f, -4.45f, 10.5f, -106, T_YELLOW);
  rail(-0.55f, 4.7f, -94.2f, -0.55f, 10.5f, -106, T_YELLOW);
  bx(-3.6f, -25, -101.6f, -1.4f, 7.6f, -100.4f, T_CONCRETE_D);
  street_lamp(-0.35f, 7.9f, -101.0f, -1, 0);

  // Blocks that frame the stairs and the landing.
  Box *w = tower(-34, -134, -8.4f, -96, -25, 43, M_PANEL, 0.97f, 0.97f, 0.95f);
  balconies(w, F_PX, 6, 32, -114, -97);
  Box *n = tower(-8.4f, -134, 2.4f, -114.4f, -25, 40, M_PANEL, 0.97f, 0.97f, 0.95f);
  Box *n2 = tower(2.4f, -134, 14, -111.2f, -25, 40, M_PANEL, 0.97f, 0.97f, 0.95f);
  n2->seed = (uint8_t)(n->seed + 4);
  balconies(n2, F_PZ, 15, 32, 2, 14);

  // Landing 2.
  Box *l = bx(-8.4f, 10.0f, -114.4f, 2.4f, 10.5f, -106, T_CONCRETE_L);
  l->tex[F_PY] = T_PAVING;
  l->fine = 2;
  bx(-6.5f, -25, -113.5f, 0.5f, 10.0f, -107, T_CONCRETE_D);
  rail(-8.3f, 10.5f, -106.05f, -4.5f, 10.5f, -106.05f, T_YELLOW);
  rail(-0.5f, 10.5f, -106.05f, 2.4f, 10.5f, -106.05f, T_YELLOW);
  // The board faces whoever comes up the stairs and points right.
  bx(-7.0f, 10.5f, -114.4f, 2.0f, 13.4f, -114.2f, T_MOSAIC);
  sign(-6.5f, 13.5f, -114.42f, 1.5f, 15.5f, -114.12f, T_KBWAY, F_PZ);
  lamp(-2.5f, 13.2f, -113.2f, V3(1.0f, 0.55f, 0.45f), 8.0f, 0, 0);
  deco(-6.6f, 10.5f, -114.2f, -5.0f, 12.8f, -114.12f, T_DOORWAY, WHITE);
  deco(-3.9f, 11.4f, -114.2f, -2.7f, 12.5f, -114.05f, T_MAILBOX, WHITE);
  wall_decal(-1.6f, 11.9f, -114.2f, F_PZ, 0.8f, 1.0f, T_POSTER3, WHITE, 1);
  wall_decal(-0.6f, 12.0f, -114.2f, F_PZ, 0.8f, 1.0f, T_POSTER1, WHITE, 1);
  bench(-7.6f, 10.5f, -110.5f, false);
  bin(-7.7f, 10.5f, -108.9f);
  floor_decal(-2.5f, 10.5f, -107.4f, 0.55f, 1.4f, 2.2f, T_ARROW, YELLOW, 0.9f);
  floor_decal(0.4f, 10.5f, -108.2f, PI / 2, 1.4f, 2.4f, T_ARROW, YELLOW, 0.9f);
  checkpoint(-2.5f, 10.5f, -108.5f, PI / 2); // 2 landing, faces the arch

  // Gallery: whole on the left, broken through on the right.
  for (int i = 0; i < 2; i++) {
    float x0 = i ? 9.0f : 2.4f, x1 = i ? 14.0f : 6.6f;
    Box *g = bx(x0, 10.0f, -111.2f, x1, 10.5f, -105.6f, T_CONCRETE_L);
    g->tex[F_PY] = T_PAVING;
    g->fine = 2;
    bx(x0 + 1.2f, -25, -109.6f, x0 + 2.6f, 10.0f, -107.4f, T_CONCRETE_D);
    bx(x0, 10.5f, -105.85f, x1, 10.65f, -105.6f, T_HAZARD);
    rail(x0, 10.65f, -105.72f, x1, 10.65f, -105.72f, T_YELLOW);
  }
  // Rebar out of both broken edges, planks across, a balustrade on either side.
  for (int i = 0; i < 6; i++) {
    float z = -110.6f + 0.9f * (float)i;
    beam(V3(6.6f, 10.25f, z), V3(7.1f + 0.2f * (float)(i % 3), 10.1f - 0.1f * (float)(i % 2), z + 0.05f), 0.03f, 0.03f, T_RUST, WHITE);
    beam(V3(9.0f, 10.2f, z + 0.3f), V3(8.4f - 0.15f * (float)(i % 2), 10.05f, z + 0.2f), 0.03f, 0.03f, T_RUST, WHITE);
  }
  for (int i = 0; i < 4; i++)
    bx(6.2f - 0.07f * (float)(i % 2), 10.5f, -109.12f + 0.56f * (float)i, 9.4f + 0.06f * (float)(i % 3), 10.57f, -108.6f + 0.56f * (float)i, T_WOOD);
  rail(6.3f, 10.5f, -109.3f, 9.3f, 10.5f, -109.3f, T_WOOD);
  rail(6.3f, 10.5f, -106.75f, 9.3f, 10.5f, -106.75f, T_WOOD);
  for (int e = 0; e < 2; e++) { // hazard edges beside the planks
    float x = e ? 9.05f : 6.35f;
    bx(x, 10.5f, -111.1f, x + 0.2f, 10.56f, -109.4f, T_HAZARD);
  }
  deco(6.7f, 3.4f, -109.8f, 9.0f, 3.9f, -106.2f, T_CONCRETE2, WHITE); // what fell
  deco(5.4f, 3.0f, -110.5f, 10.2f, 3.4f, -105.5f, T_RUBBLE, WHITE); // not solid: nobody could climb back from there
  floor_decal(4.2f, 10.5f, -108, PI / 2, 1.4f, 2.4f, T_ARROW, YELLOW, 0.9f);
  floor_decal(11.4f, 10.5f, -108, PI / 2, 1.4f, 2.4f, T_ARROW, YELLOW, 0.9f);
  street_lamp(3.2f, 10.5f, -106.2f, 0, -1);
  street_lamp(12.6f, 10.5f, -106.2f, 0, -1);
  wall_text(8.6f, 13.0f, -111.2f, F_PZ, 0.8f, "ЦОЙ ЖИВ", V3(0.25f, 0.45f, 0.75f));
  wall_decal(4.3f, 12.0f, -111.2f, F_PZ, 0.9f, 1.2f, T_POSTER2, WHITE, 1);
  dish(12.4f, 14.0f, -111.2f, F_PZ);

  // House with the arch: x 14..24, opening z -110.4..-105.6, y 10.5..15.
  Box *low = bx(14, -25, -122, 24, 10.0f, -94, M_PANEL);
  low->seed = 23;
  Box *floor_ = bx(14, 10.0f, -110.4f, 24, 10.5f, -105.6f, T_PAVING);
  floor_->fine = 2;
  Box *s = bx(14, 10.0f, -105.6f, 24, 15, -94, M_PANEL), *nn = bx(14, 10.0f, -122, 24, 15, -110.4f, M_PANEL);
  s->seed = nn->seed = 23;
  tint(s, 1.0f, 0.93f, 0.80f);
  tint(nn, 1.0f, 0.93f, 0.80f);
  s->tex[F_NZ] = nn->tex[F_PZ] = T_PLASTER;
  Box *up = tower(14, -122, 24, -94, 15, 42, M_PANEL, 1.0f, 0.93f, 0.80f);
  up->tex[F_NY] = T_CONCRETE2;
  up->seed = 23;
  balconies(up, F_NX, 18, 33, -122, -94);
  deco(14, 10.5f, -105.66f, 24, 13.5f, -105.6f, T_WALLINT, WHITE);
  deco(14, 10.5f, -110.4f, 24, 13.5f, -110.34f, T_WALLINT, WHITE);
  for (int side = 0; side < 2; side++) { // rounded shoulders of the arch
    float z = side ? -110.4f : -105.6f, in = side ? 1.0f : -1.0f;
    for (int k = 0; k < 3; k++) {
      float a0 = (float)k * 0.5236f, a1 = (float)(k + 1) * 0.5236f, r = 1.5f;
      float z0 = z + in * (r - r * cosf(a0)), y0 = 15 - r + r * sinf(a0), z1 = z + in * (r - r * cosf(a1)), y1 = 15 - r + r * sinf(a1);
      float c[8][3];
      for (int i = 0; i < 8; i++) {
        c[i][0] = i & 1 ? 24.02f : 13.98f;
        bool far_ = i & 4;
        c[i][1] = i & 2 ? 15.0f : (far_ ? y1 : y0);
        c[i][2] = far_ ? z1 : z0;
      }
      hexa(c, (const int[6]){ T_PLASTER, T_PLASTER, T_PLASTER, T_PLASTER, T_PLASTER, T_PLASTER }, V3(1, 0.95f, 0.85f), true);
    }
  }
  for (int e = 0; e < 2; e++) { // yellow portals at both ends
    float x0 = e ? 24.0f : 13.8f, x1 = e ? 24.2f : 14.0f;
    bx(x0, 10.5f, -111.0f, x1, 15.6f, -110.4f, T_YELLOW);
    bx(x0, 10.5f, -105.6f, x1, 15.6f, -105.0f, T_YELLOW);
    bx(x0, 15.0f, -110.4f, x1, 15.6f, -105.6f, T_YELLOW);
  }
  Box *board = deco(13.7f, 15.9f, -112.0f, 13.95f, 17.4f, -104.0f, T_BLUE, WHITE);
  board->tint[0] = 0.8f;
  wall_text(13.7f, 16.65f, -107.3f, F_NX, 0.74f, "КРАСНОЕ И БЕЛОЕ", V3(2.2f, 2.2f, 2.1f));
  decal(V3(13.67f, 16.65f, -111.45f), V3(0, 0, 1), V3(0, 1, 0), 0.85f, 1.1f, T_ARROW, V3(2.2f, 2.2f, 2.1f), 1);
  lamp(13.0f, 15.6f, -108, SODIUM, 8.0f, 0, 0);
  tube_lamp(16.5f, 15.0f, -108, true, TUBE);
  tube_lamp(21.0f, 15.0f, -108, true, TUBE);
  lamps[lamp_count - 2].flicker = 1;
  for (int i = 0; i < 2; i++)
    floor_decal(16.8f + 4.6f * (float)i, 10.5f, -108, PI / 2, 1.4f, 2.4f, T_ARROW, YELLOW, 0.9f);
  wall_text(19.4f, 12.9f, -110.34f, F_PZ, 0.7f, "ПИВО ТАМ", V3(1.3f, 0.3f, 0.25f));
  decal(V3(22.1f, 12.9f, -110.31f), V3(0, -1, 0), V3(1, 0, 0), 0.7f, 0.9f, T_ARROW, V3(1.3f, 0.3f, 0.25f), 1);
  wall_text(18.2f, 12.6f, -105.66f, F_NZ, 0.6f, "ЛЕХА + СВЕТА", V3(0.3f, 0.35f, 0.4f));
  tube(V3(14, 14.0f, -105.95f), V3(24, 14.0f, -105.95f), 0.13f, 0.13f, 6, T_PIPEWRAP, WHITE, false);
  deco(15.1f, 11.6f, -110.4f, 15.9f, 12.8f, -110.15f, T_METAL, WHITE); // switch box
  wall_decal(15.5f, 13.3f, -110.34f, F_PZ, 0.5f, 0.5f, T_POSTER1, WHITE, 1);
}

static void build_yard(void)
{
  // The well: floor y 10.5, x 24..44, z -118..-96, blocks on every side.
  Box *y = bx(24, 8.8f, -118, 44, 10.5f, -96, T_ASPHALT);
  y->fine = 2;
  Box *n = tower(24, -134, 44, -118, -25, 43, M_PANEL, 0.93f, 0.97f, 1.0f);
  Box *s = tower(24, -96, 44, -82, -25, 40, M_PANEL, 1.0f, 0.96f, 0.90f);
  Box *e = tower(44, -126, 54, -86, -25, 32, M_PANEL, 0.96f, 0.98f, 0.96f);
  balconies(n, F_PZ, 12, 34, 24, 38);
  balconies(s, F_NZ, 16, 34, 24, 36);
  (void)e;

  // Krasnoe & Beloe faces the arch.
  Box *shop = bx(31, 10.5f, -113, 38.4f, 15.5f, -103, T_PLASTER);
  faces(shop, T_PLASTER, T_ROOF, T_BLACK);
  shop->tex[F_NX] = T_BRICK;
  tint(shop, 1.0f, 0.98f, 0.94f);
  sign(30.66f, 13.55f, -112.0f, 31.0f, 15.55f, -104.0f, T_KRASNOE, F_NX);
  for (int i = 0; i < 2; i++) {
    float z = i ? -112.7f : -106.6f;
    deco(30.9f, 11.0f, z, 31.0f, 12.95f, z + 3.4f, T_SHOPGLASS2, WHITE);
    bx(30.8f, 10.5f, z - 0.1f, 31.0f, 11.0f, z + 3.5f, T_RED);
  }
  deco(30.86f, 10.6f, -109.0f, 31.0f, 12.9f, -107.0f, T_SHOPDOOR, WHITE);
  bx(29.3f, 10.5f, -110.2f, 31.0f, 10.66f, -105.8f, T_STAIRS);
  bx(29.5f, 13.05f, -109.8f, 31.0f, 13.2f, -106.2f, T_RED);
  for (int k = 0; k < 2; k++)
    beam(V3(29.6f, 13.2f, -109.6f + 3.2f * (float)k), V3(31.0f, 14.0f, -109.6f + 3.2f * (float)k), 0.03f, 0.03f, T_METAL, WHITE);
  lamp(29.6f, 12.7f, -111.2f, SHOP, 8.0f, 0, 0);
  lamp(29.6f, 12.7f, -104.8f, SHOP, 8.0f, 0, 0);
  lamp(29.0f, 14.2f, -108.0f, REDLIT, 9.0f, 0, 0);
  crates(30.3f, 10.5f, -111.6f, 4);
  crates(30.3f, 10.5f, -112.6f, 2);
  crates(29.6f, 10.5f, -112.6f, 1);
  bin(30.2f, 10.5f, -105.2f);
  wall_decal(35.6f, 12.4f, -103, F_PZ, 1.0f, 1.3f, T_POSTER2, WHITE, 1);
  wall_decal(33.2f, 12.3f, -103, F_PZ, 1.0f, 1.3f, T_POSTER3, WHITE, 1);
  street_lamp(25.4f, 10.5f, -113.4f, 1, 0);
  street_lamp(24.55f, 10.5f, -104.4f, 1, 0);
  floor_decal(26.6f, 10.5f, -108, PI / 2, 1.4f, 2.4f, T_ARROW, YELLOW, 0.9f);
  floor_decal(28.0f, 10.5f, -105.0f, 1, 5, 4, T_PUDDLE, WHITE, 1);
  floor_decal(27.0f, 10.5f, -111.4f, 1, 4, 4, T_STAIN, WHITE, 1);
  // Garden along the north wall.
  bx(24.2f, 10.5f, -118, 44, 10.72f, -114.6f, T_CONCRETE2)->tex[F_PY] = T_GROUND;
  tree(27.5f, 10.72f, -116.4f, 7.0f, 5);
  tree(33.5f, 10.72f, -116.6f, 8.0f, 9);
  for (int i = 0; i < 12; i++)
    grass(25.0f + 1.5f * (float)i, 10.72f, -115.4f - 0.17f * (float)(hash2(i, 1, 90) % 12), 1.3f, i);
  bench(30.2f, 10.5f, -114.0f, true);
  Box *dump = bx(39.4f, 10.5f, -114.0f, 41.4f, 11.7f, -112.6f, T_GREEN);
  dump->tex[F_PY] = T_RUBBLE;
  // Iron stairs up the south side.
  floor_decal(24.9f, 10.5f, -103.2f, PI, 1.2f, 2.0f, T_ARROW, PAINT, 0.9f);
  wall_text(27.2f, 13.6f, -96, F_NZ, 0.8f, "НА КРЫШУ", V3(1.5f, 1.25f, 0.4f));
  decal(V3(24.1f, 13.6f, -96.03f), V3(0, 1, 0), V3(1, 0, 0), 0.8f, 1.1f, T_ARROW, V3(1.5f, 1.25f, 0.4f), 1);
  wall_lamp(26.6f, 14.4f, -96.15f, F_NZ, SODIUM, 7.0f);
  stairs(0, -99.5f, 2.2f, 26, 10.5f, 36.4f, 15.5f, ST_IRON);
  rail(26.2f, 10.7f, -98.45f, 36.4f, 15.5f, -98.45f, T_YELLOW);
  rail(26.2f, 10.7f, -100.55f, 36.4f, 15.5f, -100.55f, T_YELLOW);
  for (int k = 0; k < 2; k++) {
    float x = 30.4f + 4.0f * (float)k, h = 10.5f + (x - 26.0f) * 0.48f - 0.2f;
    deco(x - 0.05f, 10.5f, -98.5f, x + 0.05f, h, -98.4f, T_RUST, WHITE);
    deco(x - 0.05f, 10.5f, -100.6f, x + 0.05f, h, -100.5f, T_RUST, WHITE);
  }
  Box *la = bx(36.4f, 15.36f, -103, 38.6f, 15.5f, -98.4f, T_RUSTDARK);
  la->tex[F_PY] = T_GRATE;
  for (int k = 0; k < 2; k++)
    deco(38.45f, 10.5f, k ? -98.55f : -102.95f, 38.55f, 15.4f, k ? -98.45f : -102.85f, T_RUST, WHITE);
  rail(36.4f, 15.5f, -98.45f, 38.6f, 15.5f, -98.45f, T_YELLOW);
  rail(38.5f, 15.5f, -98.5f, 38.5f, 15.5f, -99.9f, T_YELLOW);
  rail(38.5f, 15.5f, -101.7f, 38.5f, 15.5f, -103, T_YELLOW);
  pickup(28.2f, 11.5f, -103.2f, ITEM_EXTINGUISHER);
  checkpoint(27.2f, 10.5f, -108, PI / 2); // 3 in front of Krasnoe & Beloe

  // Shop roof.
  parapet(31, -113, 31.35f, -103, 15.5f);
  parapet(31, -113, 38.4f, -112.65f, 15.5f);
  parapet(38.05f, -113, 38.4f, -103, 15.5f);
  parapet(31, -103.35f, 36.3f, -103, 15.5f);
  vent(33.2f, 15.5f, -109.8f);
  antenna(36.6f, 15.5f, -111.4f, 2.6f);
  bx(34.2f, 15.5f, -106.8f, 36.4f, 15.95f, -105.9f, T_CARPET); // somebody's summer sofa
  bx(34.2f, 15.95f, -106.8f, 36.4f, 16.4f, -106.5f, T_CARPET);
  crates(36.9f, 15.5f, -106.3f, 1);
}

static void build_scaffold(void)
{
  // Zigzag up the east block. Lane A x 41.85..43.95, lane B x 39.55..41.65.
  Box *l0 = bx(40, 15.36f, -103, 44, 15.5f, -98.4f, T_RUSTDARK);
  l0->tex[F_PY] = T_WOOD;
  bx(38.5f, 15.5f, -101.25f, 40.2f, 15.57f, -100.75f, T_WOOD);
  bx(38.4f, 15.5f, -100.7f, 40.15f, 15.57f, -100.2f, T_WOOD);
  bx(38.42f, 15.5f, -101.6f, 38.62f, 15.54f, -99.95f, T_HAZARD);
  rail(40, 15.5f, -98.45f, 44, 15.5f, -98.45f, T_YELLOW);
  rail(40.05f, 15.5f, -98.5f, 40.05f, 15.5f, -99.9f, T_YELLOW);
  rail(40.05f, 15.5f, -101.7f, 40.05f, 15.5f, -103, T_YELLOW);
  rail(40.05f, 15.5f, -102.95f, 41.75f, 15.5f, -102.95f, T_YELLOW);

  stairs(2, 42.9f, 2.0f, -103, 15.5f, -112, 21, ST_IRON);
  stairs(2, 40.6f, 2.0f, -112, 21, -103, 26.5f, ST_IRON);
  stairs(2, 42.9f, 2.0f, -103, 26.5f, -112, 32, ST_IRON);
  rail(41.85f, 15.7f, -103.2f, 41.85f, 21, -112, T_YELLOW);
  rail(41.6f, 21.2f, -111.8f, 41.6f, 26.5f, -103, T_YELLOW);
  rail(39.6f, 21.2f, -111.8f, 39.6f, 26.5f, -103, T_YELLOW);
  rail(41.85f, 26.7f, -103.2f, 41.85f, 32, -112, T_YELLOW);

  Box *la = bx(39.4f, 20.86f, -114.8f, 44, 21, -112, T_RUSTDARK);
  la->tex[F_PY] = T_WOOD;
  rail(39.45f, 21, -112, 39.45f, 21, -114.75f, T_YELLOW);
  rail(39.45f, 21, -114.75f, 44, 21, -114.75f, T_YELLOW);
  Box *lb = bx(39.4f, 26.36f, -103, 44, 26.5f, -100.2f, T_RUSTDARK);
  lb->tex[F_PY] = T_WOOD;
  rail(39.45f, 26.5f, -100.25f, 39.45f, 26.5f, -103, T_YELLOW);
  rail(39.45f, 26.5f, -100.25f, 44, 26.5f, -100.25f, T_YELLOW);
  Box *lc = bx(41.8f, 31.86f, -114.8f, 44.1f, 32, -112, T_RUSTDARK);
  lc->tex[F_PY] = T_WOOD;
  rail(41.85f, 32, -112, 41.85f, 32, -114.75f, T_YELLOW);
  rail(41.85f, 32, -114.75f, 44, 32, -114.75f, T_YELLOW);

  // Tubes and braces of the scaffold.
  static const float px[2] = { 39.4f, 41.73f }, pz[4] = { -100.2f, -103.0f, -112.0f, -114.8f };
  for (int i = 0; i < 2; i++)
    for (int k = 0; k < 4; k++)
      tube(V3(px[i], 10.5f, pz[k]), V3(px[i], 34, pz[k]), 0.05f, 0.05f, 5, T_RUST, WHITE, false);
  for (int f = 0; f < 4; f++) {
    float y0 = 10.7f + 5.5f * (float)f;
    beam(V3(39.4f, y0, f % 2 ? -103.0f : -112.0f), V3(39.4f, y0 + 5.2f, f % 2 ? -112.0f : -103.0f), 0.05f, 0.05f, T_RUST, WHITE);
    beam(V3(39.4f, y0 + 4.9f, -103.0f), V3(39.4f, y0 + 4.9f, -112.0f), 0.05f, 0.05f, T_RUST, WHITE);
  }
  // Green safety net on the north half, torn below.
  decal(V3(39.3f, 29.2f, -109.4f), V3(0, 0, 1), V3(0, 1, 0), 5.2f, 4.4f, T_MESH, V3(0.5f, 1.3f, 0.75f), 0.85f);
  decal(V3(39.3f, 24.2f, -110.6f), V3(0, 0, 1), V3(0, 1, 0), 2.8f, 4.4f, T_MESH, V3(0.5f, 1.3f, 0.75f), 0.85f);
  wall_lamp(43.85f, 18.6f, -102.4f, F_NX, SODIUM, 8.0f);
  wall_lamp(43.85f, 24.0f, -113.4f, F_NX, SODIUM, 8.0f);
  wall_lamp(43.85f, 29.4f, -101.6f, F_NX, SODIUM, 8.0f);
  wall_decal(44, 17.6f, -100.6f, F_NX, 1.0f, 1.6f, T_ARROW, V3(1.5f, 1.25f, 0.4f), 0.95f);
  wall_decal(44, 23.2f, -113.4f, F_NX, 1.0f, 1.6f, T_ARROW, V3(1.5f, 1.25f, 0.4f), 0.95f);
  wall_decal(44, 28.6f, -101.0f, F_NX, 1.0f, 1.6f, T_ARROW, V3(1.5f, 1.25f, 0.4f), 0.95f);
}

static void build_roof(void)
{
  // Roof of the east block, y 32: a children's playground, of all things.
  parapet(44, -118, 44.35f, -114.9f, 32);
  parapet(44, -111.9f, 44.35f, -96, 32);
  parapet(44, -126, 54, -125.65f, 32);
  parapet(44, -86.35f, 54, -86, 32);
  parapet(53.65f, -126, 54, -113, 32);
  parapet(53.65f, -109, 54, -86, 32);
  bx(53.5f, 32, -113.1f, 54.1f, 34.6f, -112.9f, T_YELLOW);
  bx(53.5f, 32, -109.1f, 54.1f, 34.6f, -108.9f, T_YELLOW);
  Box *g = deco(53.6f, 34.6f, -113.1f, 54.0f, 35.5f, -108.9f, T_BLUE, WHITE);
  (void)g;
  wall_text(53.6f, 35.05f, -111, F_NX, 0.62f, "СВЕТОФОР", V3(2.2f, 2.2f, 2.0f));
  lamp(53.0f, 34.6f, -111, SODIUM, 7.0f, 0, 0);
  floor_decal(47.6f, 32, -111.2f, PI / 2, 1.4f, 2.4f, T_ARROW, YELLOW, 0.9f);
  floor_decal(51.4f, 32, -111.1f, PI / 2, 1.4f, 2.4f, T_ARROW, YELLOW, 0.9f);
  street_lamp(45.2f, 32, -110.6f, 1, 0);
  street_lamp(52.8f, 32, -118.6f, -1, 0);

  // Sandpit with a mushroom canopy.
  bx(46.2f, 32, -118.4f, 49.4f, 32.2f, -115.2f, T_GROUND)->tint[2] = 0.8f;
  bx(46.2f, 32, -118.5f, 49.4f, 32.36f, -118.3f, T_BLUE);
  bx(46.2f, 32, -115.3f, 49.4f, 32.36f, -115.1f, T_RED);
  bx(46.1f, 32, -118.5f, 46.3f, 32.36f, -115.1f, T_YELLOW);
  bx(49.3f, 32, -118.5f, 49.5f, 32.36f, -115.1f, T_GREEN);
  tube(V3(47.0f, 32.2f, -117.4f), V3(47.0f, 34.2f, -117.4f), 0.08f, 0.08f, 6, T_WHITE, V3(0.8f, 0.8f, 0.76f), false);
  tube(V3(47.0f, 34.05f, -117.4f), V3(47.0f, 34.7f, -117.4f), 1.15f, 0.1f, 9, T_RED, WHITE, true);
  // Swings.
  for (int e = 0; e < 2; e++) {
    float x = e ? 50.0f : 46.4f;
    beam(V3(x, 32, -122.6f), V3(x, 34.5f, -121.6f), 0.08f, 0.08f, T_BLUE, WHITE);
    beam(V3(x, 32, -120.6f), V3(x, 34.5f, -121.6f), 0.08f, 0.08f, T_BLUE, WHITE);
  }
  beam(V3(46.3f, 34.5f, -121.6f), V3(50.1f, 34.5f, -121.6f), 0.09f, 0.09f, T_BLUE, WHITE);
  for (int e = 0; e < 2; e++) {
    float x = 47.3f + 1.8f * (float)e, lean = e ? 0.35f : -0.1f;
    beam(V3(x - 0.22f, 34.5f, -121.6f), V3(x - 0.22f, 32.6f, -121.6f + lean), 0.02f, 0.02f, T_METAL, WHITE);
    beam(V3(x + 0.22f, 34.5f, -121.6f), V3(x + 0.22f, 32.6f, -121.6f + lean), 0.02f, 0.02f, T_METAL, WHITE);
    deco(x - 0.28f, 32.55f, -121.75f + lean, x + 0.28f, 32.6f, -121.45f + lean, T_WOOD, WHITE);
  }
  // Slide.
  stairs(2, 52.2f, 0.8f, -119.4f, 32, -121.4f, 34, ST_IRON);
  bx(51.7f, 33.9f, -122.4f, 52.7f, 34, -121.4f, T_RED);
  beam(V3(52.2f, 33.95f, -122.3f), V3(52.2f, 32.25f, -125.0f), 0.8f, 0.05f, T_METAL, WHITE);
  beam(V3(51.8f, 34.1f, -122.3f), V3(51.8f, 32.4f, -125.0f), 0.06f, 0.3f, T_RED, WHITE);
  beam(V3(52.6f, 34.1f, -122.3f), V3(52.6f, 32.4f, -125.0f), 0.06f, 0.3f, T_RED, WHITE);
  for (int i = 0; i < 5; i++)
    block(51.8f, 32, -125.0f + 0.52f * (float)i, 52.6f, 32.35f + 0.33f * (float)i, -124.5f + 0.52f * (float)i);
  // Lift machine room, vents, aerials.
  Box *hut = bx(46, 32, -98, 51, 35, -92, T_BRICK);
  hut->tex[F_PY] = T_ROOF;
  bx(45.8f, 35, -98.2f, 51.2f, 35.2f, -91.8f, T_CONCRETE2)->tex[F_PY] = T_ROOF;
  deco(47.8f, 32, -98.08f, 49.2f, 34.3f, -98.0f, T_DOORWAY, WHITE);
  wall_lamp(48.5f, 34.6f, -98.15f, F_NZ, TUBE, 7.0f);
  wall_text(46.8f, 33.6f, -98, F_NZ, 0.5f, "220", V3(1.5f, 0.35f, 0.3f));
  antenna(47.0f, 35.2f, -94, 3.6f);
  antenna(50.2f, 35.2f, -96, 2.8f);
  dish(48.5f, 34.0f, -92, F_PZ);
  vent(46.0f, 32, -103.4f);
  vent(51.8f, 32, -104.6f);
  vent(47.0f, 32, -88.6f);
  bench(46.2f, 32, -107.4f, false);
  cable(V3(47.0f, 38.4f, -94), V3(44, 41, -119), 2.0f);
  checkpoint(47, 32, -111, PI / 2); // 4 roof, faces the gate to Svetofor

  // Broken bridge to the plateau: step down onto the slab, a plank up.
  Box *a = bx(54, 31.5f, -113, 57.4f, 32, -109, T_CONCRETE_L);
  a->tex[F_PY] = T_ASPHALT;
  Box *m = bx(57.7f, 31.0f, -113.2f, 61.2f, 31.55f, -108.7f, T_CONCRETE_L);
  m->tex[F_PY] = T_ASPHALT;
  bx(58.6f, -25, -112, 60.2f, 31.0f, -110, T_CONCRETE_D);
  bx(61.0f, 31.55f, -111.6f, 62.7f, 31.75f, -110.4f, T_WOOD);
  for (int i = 0; i < 5; i++) {
    float z = -112.6f + 0.8f * (float)i;
    beam(V3(57.3f, 31.75f, z), V3(57.8f, 31.6f, z + 0.1f), 0.03f, 0.03f, T_RUST, WHITE);
    beam(V3(61.2f, 31.3f, z), V3(61.9f, 31.15f + 0.1f * (float)(i % 2), z), 0.03f, 0.03f, T_RUST, WHITE);
  }
  rail(54, 32, -112.95f, 57.4f, 32, -112.95f, T_YELLOW);
  rail(54, 32, -109.05f, 57.4f, 32, -109.05f, T_YELLOW);
  floor_decal(55.8f, 32, -111, PI / 2, 1.3f, 2.2f, T_ARROW, YELLOW, 0.9f);
}

static void build_plateau(void)
{
  Box *p = bx(62.5f, 30, -124, 92, 32, -96, T_CONCRETE2);
  p->tex[F_PY] = T_ASPHALT;
  p->fine = 2;
  for (int i = 0; i < 6; i++)
    bx(65.0f + 9.0f * (float)(i % 3), -25, i < 3 ? -121.0f : -101.0f, 67.0f + 9.0f * (float)(i % 3), 30, i < 3 ? -119.0f : -99.0f, T_CONCRETE_D);
  // Edges: chain-link on posts.
  for (int k = 0; k < 2; k++) {
    float z = k ? -96.1f : -123.9f;
    for (int i = 0; i < 7; i++) {
      float x = 62.6f + 3.0f * (float)i;
      tube(V3(x, 32, z), V3(x, 34.4f, z), 0.04f, 0.04f, 5, T_RUST, WHITE, false);
      if (i < 7)
        decal(V3(x + 1.5f, 33.2f, z), V3(1, 0, 0), V3(0, 1, 0), 3.0f, 2.3f, T_MESH, WHITE, 1);
    }
    block(62.5f, 32, z - 0.05f, 83.6f, 34.4f, z + 0.05f);
  }
  for (int k = 0; k < 2; k++)
    bx(62.5f, 32, k ? -109.0f : -124, 62.75f, 32.6f, k ? -96 : -113.0f, T_PARAPET);

  // Svetofor: a warehouse of profiled sheet.
  Box *h = bx(67, 32, -123.4f, 79.4f, 37.6f, -114.4f, T_SHEET);
  h->tex[F_PY] = T_ROOF;
  static const float roof[8][3] = { { 66.7f, 37.6f, -123.6f }, { 79.7f, 37.6f, -123.6f }, { 66.7f, 39.2f, -119.0f }, { 79.7f, 39.2f, -119.0f },
                                    { 66.7f, 37.6f, -114.2f }, { 79.7f, 37.6f, -114.2f }, { 66.7f, 39.2f, -118.8f }, { 79.7f, 39.2f, -118.8f } };
  hexa(roof, (const int[6]){ T_SHEETBLUE, T_SHEETBLUE, T_RUST, T_SHEET, T_RUST, T_RUST }, WHITE, true);
  sign(66.6f, 35.3f, -122.8f, 67, 37.3f, -114.8f, T_SVETOFOR, F_NX);
  deco(66.88f, 32, -121.4f, 67, 34.9f, -118.4f, T_SHUTTER, WHITE);
  deco(66.86f, 32, -117.6f, 67, 34.4f, -115.6f, T_SHOPDOOR, WHITE);
  bx(65.7f, 34.7f, -121.8f, 67, 34.85f, -115.2f, T_SHEETBLUE);
  lamp(65.6f, 34.4f, -118.4f, V3(0.55f, 0.95f, 0.65f), 9.0f, 0, 0);
  lamp(64.8f, 33.8f, -116.0f, SHOP, 6.0f, 0, 0);
  wall_decal(74.0f, 34.0f, -114.4f, F_PZ, 1.2f, 1.5f, T_POSTER2, WHITE, 1);
  wall_text(70.6f, 36.4f, -114.4f, F_PZ, 0.8f, "СКЛАД", V3(0.5f, 0.6f, 0.75f));
  wall_lamp(77.0f, 36.0f, -114.25f, F_PZ, SODIUM, 9.0f);
  // Goods on pallets along the wall, clear of the run-up lane.
  for (int i = 0; i < 4; i++) {
    float x = 69.0f + 2.3f * (float)i;
    pallet(x, 32, -113.6f, 1.6f, 1.1f);
    if (i != 1)
      bx(x - 0.7f, 32.16f, -114.1f, x + 0.7f, 33.2f + 0.5f * (float)(i % 3), -113.1f, i % 2 ? T_CARDBOARD : T_BEER);
  }
  // Trolley park.
  rail(72.4f, 32, -102.4f, 77.4f, 32, -102.4f, T_BLUE);
  rail(77.4f, 32, -102.4f, 77.4f, 32, -99.4f, T_BLUE);
  deco(72.3f, 34.0f, -102.5f, 77.5f, 34.7f, -102.35f, T_BLUE, WHITE);
  deco(72.3f, 32, -102.45f, 72.42f, 34.7f, -102.35f, T_BLUE, WHITE);
  deco(77.38f, 32, -102.45f, 77.5f, 34.7f, -102.35f, T_BLUE, WHITE);
  wall_text(74.9f, 34.35f, -102.5f, F_NZ, 0.5f, "ТЕЛЕЖКИ", V3(2.2f, 2.2f, 2.0f));
  lamp(74.9f, 34.0f, -103.4f, SHOP, 7.0f, 0, 0);
  pickup(74, 33.0f, -104, ITEM_CART);
  floor_decal(76.4f, 32, -106.5f, 0.75f, 1.6f, 2.6f, T_ARROW, YELLOW, 0.9f);
  floor_decal(78.6f, 32, -110.6f, 1.15f, 1.6f, 2.6f, T_ARROW, YELLOW, 0.9f);
  // Van, container, tyres, lamp posts.
  Box *c = bx(65.0f, 32, -99.8f, 71.0f, 34.5f, -97.4f, T_SHEETBLUE);
  c->tex[F_PX] = T_SHUTTER;
  c->tex[F_PY] = T_RUST;
  car(80.4f, 32, -100.4f, 0.4f, 1.2f, 1.15f, 1.05f);
  for (int i = 0; i < 4; i++)
    tube(V3(72.0f + 0.1f * (float)(i % 2), 32 + 0.24f * (float)i, -97.6f), V3(72.0f + 0.1f * (float)(i % 2), 32.22f + 0.24f * (float)i, -97.6f), 0.4f, 0.4f, 10, T_TYRE, WHITE, true);
  block(71.7f, 32, -98.0f, 72.4f, 33.0f, -97.2f);
  barrel(82.4f, 32, -116.2f, T_RUST);
  barrel(82.0f, 32, -117.0f, T_BLUE);
  street_lamp(63.6f, 32, -104.6f, 1, 0);
  street_lamp(82.4f, 32, -106.4f, -1, 0);
  floor_decal(70, 32, -108, 0.3f, 6, 5, T_PUDDLE, WHITE, 1);
  floor_decal(76, 32, -110, 1.3f, 4, 4, T_CRACK, WHITE, 1);
  checkpoint(67.5f, 32, -105, PI / 2); // 5 plateau

  // Concrete fence with the boarded gate.
  bx(83.6f, 32, -124, 84.4f, 36.6f, -113.2f, T_FENCE);
  bx(83.6f, 32, -110.8f, 84.4f, 36.6f, -96, T_FENCE);
  bx(83.6f, 34.6f, -113.2f, 84.4f, 36.6f, -110.8f, T_FENCE);
  bx(83.4f, 32, -113.5f, 84.6f, 34.9f, -113.2f, T_YELLOW);
  bx(83.4f, 32, -110.8f, 84.6f, 34.9f, -110.5f, T_YELLOW);
  bx(83.4f, 34.6f, -113.5f, 84.6f, 34.9f, -110.5f, T_YELLOW);
  Box *bw = deco(83.3f, 35.1f, -114.6f, 83.6f, 36.1f, -109.4f, T_BLUE, WHITE);
  (void)bw;
  wall_text(83.3f, 35.6f, -112, F_NX, 0.62f, "К ПОЕЗДАМ", V3(2.2f, 2.2f, 2.0f));
  lamp(82.6f, 35.0f, -112, SODIUM, 8.0f, 0, 0);
  for (int i = 0; i < 9; i++) { // barbed wire
    float z = -123.6f + 3.0f * (float)i;
    beam(V3(84, 36.6f, z), V3(83.6f, 37.2f, z), 0.05f, 0.05f, T_RUST, WHITE);
  }
  for (int i = 0; i < 2; i++)
    beam(V3(83.85f - 0.2f * (float)i, 36.8f + 0.3f * (float)i, -124), V3(83.85f - 0.2f * (float)i, 36.8f + 0.3f * (float)i, -96), 0.025f, 0.025f, T_RUSTDARK, WHITE);
  // Boards: one solid sheet for the ram, planks to look at.
  Box *b = bx(83.85f, 32.05f, -113.15f, 84.15f, 34.55f, -110.85f, T_WOOD);
  b->kind = BK_BOARDS;
  tint(b, 0.72f, 0.70f, 0.66f);
  for (int i = 0; i < 6; i++) {
    Box *q = deco(83.72f, 32.1f + 0.41f * (float)i, -113.15f + 0.02f * (float)(i % 3), 83.84f, 32.44f + 0.41f * (float)i, -110.85f - 0.02f * (float)(i % 2), T_WOOD, V3(1.0f, 0.97f, 0.92f));
    q->kind = BK_BOARDS;
  }
  Box *q = deco(83.66f, 32.0f, -112.2f, 83.74f, 34.6f, -111.85f, T_WOOD, V3(0.85f, 0.8f, 0.76f));
  q->kind = BK_BOARDS;
  wall_text(83.6f, 33.4f, -108.0f, F_NX, 0.7f, "ТАРАНЬ!", V3(1.5f, 0.32f, 0.26f));
  decal(V3(83.57f, 33.4f, -109.9f), V3(0, 1, 0), V3(0, 0, -1), 0.7f, 1.0f, T_ARROW, V3(1.5f, 0.32f, 0.26f), 1);
}

static void train_box(float x0, float y0, float z0, float x1, float y1, float z1, int side, int top, bool solid)
{
  Box *b = bx(x0, y0, z0, x1, y1, z1, side);
  b->tex[F_PY] = (uint16_t)top;
  b->solid = solid;
  b->kind = BK_TRAIN;
}

static void build_platform(void)
{
  Box *y = bx(84, 30, -124, 124, 32, -98, T_CONCRETE2);
  y->tex[F_PY] = T_GROUND;
  Box *p = bx(88, 32, -114.6f, 124, 34.5f, -102, T_CONCRETE2);
  p->tex[F_PY] = T_PAVING;
  p->fine = 2;
  Box *lip = bx(88, 34.3f, -114.7f, 124, 34.52f, -114.2f, T_CONCRETE_L);
  lip->tex[F_PY] = T_YELLOW;
  stairs(0, -112, 3.0f, 84.6f, 32, 88, 34.5f, ST_CONCRETE);
  rail(84.8f, 32.3f, -110.45f, 88, 34.5f, -110.45f, T_BLUE);
  rail(84.8f, 32.3f, -113.55f, 88, 34.5f, -113.55f, T_BLUE);
  rail(88.05f, 34.5f, -110.4f, 88.05f, 34.5f, -102, T_BLUE);
  bx(88, 34.5f, -102.3f, 124, 36.9f, -102, T_FENCE);
  // Track.
  bx(84.4f, 32, -120.4f, 140, 33.1f, -114.7f, T_RUBBLE);
  for (int i = 0; i < 34; i++)
    deco(85.4f + 1.15f * (float)i, 33.1f, -118.9f, 85.7f + 1.15f * (float)i, 33.22f, -115.5f, T_CONCRETE2, WHITE);
  for (int i = 0; i < 2; i++)
    deco(84.4f, 33.22f, i ? -118.0f : -116.45f, 124, 33.4f, i ? -117.9f : -116.35f, T_RUST, V3(1.2f, 1.1f, 1.05f));
  bx(84.4f, 32, -124, 124, 34.6f, -123.7f, T_FENCE);
  for (int i = 0; i < 6; i++)
    grass(86.0f + 5.0f * (float)i, 32, -121.8f, 1.6f, 40 + i);
  // Catenary masts.
  for (int i = 0; i < 4; i++) {
    float x = 90.0f + 11.0f * (float)i;
    beam(V3(x, 32, -121.2f), V3(x, 41, -121.2f), 0.25f, 0.25f, T_METAL, WHITE);
    beam(V3(x, 40.2f, -121.2f), V3(x, 40.0f, -116.6f), 0.08f, 0.08f, T_RUST, WHITE);
    beam(V3(x, 41, -121.2f), V3(x, 40.1f, -117.4f), 0.03f, 0.03f, T_RUST, WHITE);
  }
  beam(V3(84.4f, 39.7f, -117.1f), V3(124, 39.7f, -117.1f), 0.03f, 0.03f, T_BLACK, WHITE);
  beam(V3(84.4f, 40.6f, -117.1f), V3(124, 40.6f, -117.1f), 0.03f, 0.03f, T_BLACK, WHITE);
  // Canopy with a clock, benches, the timetable.
  for (int i = 0; i < 4; i++) {
    float x = 95.0f + 6.0f * (float)i;
    bx(x - 0.12f, 34.5f, -108.1f, x + 0.12f, 38.0f, -107.9f, T_BLUE);
    beam(V3(x, 37.0f, -108), V3(x, 38.2f, -110.4f), 0.1f, 0.1f, T_BLUE, WHITE);
    beam(V3(x, 37.0f, -108), V3(x, 38.2f, -105.6f), 0.1f, 0.1f, T_BLUE, WHITE);
  }
  static const float cn[8][3] = { { 93, 38.0f, -111.2f }, { 115, 38.0f, -111.2f }, { 93, 38.5f, -111.2f }, { 115, 38.5f, -111.2f },
                                  { 93, 37.8f, -108.0f }, { 115, 37.8f, -108.0f }, { 93, 37.95f, -108.0f }, { 115, 37.95f, -108.0f } };
  static const float cs[8][3] = { { 93, 37.8f, -108.0f }, { 115, 37.8f, -108.0f }, { 93, 37.95f, -108.0f }, { 115, 37.95f, -108.0f },
                                  { 93, 38.0f, -104.8f }, { 115, 38.0f, -104.8f }, { 93, 38.5f, -104.8f }, { 115, 38.5f, -104.8f } };
  static const int ct[6] = { T_BLUE, T_BLUE, T_RUST, T_SHEET, T_BLUE, T_BLUE };
  hexa(cn, ct, WHITE, true);
  hexa(cs, ct, WHITE, true);
  block(93, 37.9f, -111.2f, 115, 38.4f, -104.8f);
  for (int i = 0; i < 3; i++)
    tube_lamp(98.0f + 6.0f * (float)i, 37.75f, -108, true, V3(0.85f, 0.95f, 0.85f));
  deco(100.9f, 36.4f, -110.3f, 103.1f, 37.5f, -110.2f, T_BLUE, WHITE);
  deco(97.5f, 36.6f, -110.6f, 98.5f, 37.6f, -110.4f, T_CLOCK, WHITE);
  deco(103.8f, 35.8f, -108.12f, 105.6f, 37.4f, -108.0f, T_SCREEN, WHITE);
  wall_text(102.0f, 36.95f, -110.3f, F_NZ, 0.42f, "101 КМ", V3(2.2f, 2.2f, 2.0f));
  bench(97.0f, 34.5f, -106.8f, true);
  bench(103.0f, 34.5f, -106.8f, true);
  bench(109.0f, 34.5f, -106.8f, true);
  bin(100.0f, 34.5f, -106.8f);
  Box *kassa = bx(90.4f, 34.5f, -105.6f, 93.4f, 37.2f, -102.4f, T_PLASTER);
  kassa->tex[F_PY] = T_RUST;
  deco(91.2f, 35.5f, -105.68f, 92.6f, 36.4f, -105.6f, T_GLAZED_LIT, WHITE);
  wall_text(91.9f, 36.8f, -105.6f, F_NZ, 0.45f, "КАССА", V3(0.4f, 0.5f, 0.8f));
  street_lamp(90.0f, 34.5f, -109.4f, 1, 0);
  street_lamp(119.0f, 34.5f, -109.4f, -1, 0);
  for (int i = 0; i < 3; i++)
    floor_decal(92.5f + 4.0f * (float)i, 34.5f, -112.4f, PI / 2, 1.4f, 2.4f, T_ARROW, YELLOW, 0.9f);
  checkpoint(90, 34.5f, -111.4f, PI / 2); // 6 platform

  // Train: two cars, the doors open at x 104.
  for (int c = 0; c < 2; c++) {
    float x0 = 92.0f + 14.5f * (float)c, x1 = x0 + 14.0f;
    for (int half = 0; half < 2; half++) { // either side of the doorway
      float a = half ? x0 + 12.8f : x0, b = half ? x1 : x0 + 11.2f;
      if (c == 1) {
        if (half)
          continue;
        b = x1;
      }
      train_box(a, 34.2f, -118.2f, b, 37.4f, -114.86f, T_TRAINWIN, T_RUST, true);
    }
    train_box(x0 + 0.1f, 37.4f, -118.0f, x1 - 0.1f, 37.75f, -115.05f, T_METAL, T_RUST, true);
    train_box(x0 + 0.2f, 33.5f, -118.0f, x1 - 0.2f, 34.2f, -115.0f, T_TRAINLOW, T_BLACK, true);
    for (int k = 0; k < 4; k++)
      train_box(x0 + 1.6f + (float)(k % 2) * 1.5f + (float)(k / 2) * 8.6f, 33.4f, -117.95f, x0 + 2.5f + (float)(k % 2) * 1.5f + (float)(k / 2) * 8.6f, 34.1f, -115.1f, T_TYRE, T_BLACK, false);
    for (int k = 0; k < 3; k++)
      train_box(x0 + 2.5f + 4.0f * (float)k, 37.75f, -117.2f, x0 + 4.0f + 4.0f * (float)k, 38.0f, -115.9f, T_METAL, T_RUST, false);
  }
  train_box(103.2f, 34.2f, -118.2f, 104.8f, 34.5f, -114.86f, T_METAL, T_GRATE, true);  // vestibule
  train_box(103.2f, 34.5f, -118.2f, 104.8f, 37.4f, -117.6f, T_GLAZED_LIT, T_RUST, true);
  train_box(103.2f, 36.7f, -118.2f, 104.8f, 37.4f, -114.86f, T_LAMP, T_RUST, false);
  train_box(102.4f, 34.45f, -114.88f, 103.25f, 36.8f, -114.78f, T_TRAINDOOR, T_RUST, false); // leaves slid open
  train_box(104.75f, 34.45f, -114.88f, 105.6f, 36.8f, -114.78f, T_TRAINDOOR, T_RUST, false);
  train_box(106.0f, 34.3f, -117.6f, 106.5f, 37.0f, -115.4f, T_RUBBER, T_BLACK, false); // gangway
  Box *front = bx(91.8f, 34.2f, -118.2f, 92.0f, 37.4f, -114.86f, T_TRAINLOW);
  front->tex[F_NX] = T_TRAINFRONT;
  front->kind = BK_TRAIN;
  train_box(94.0f, 38.0f, -117.4f, 95.6f, 38.1f, -115.7f, T_RUST, T_RUST, false); // pantograph base
  lamp(104, 36.3f, -114.4f, V3(1.0f, 0.85f, 0.55f), 8.0f, 0, 0);
  lamp(91.0f, 35.4f, -116.5f, V3(0.9f, 0.85f, 0.7f), 7.0f, 0, 0);
}

static void build_far(void)
{
  Box *low = bx(-105, -26, -215, 160, -25, 85, T_GROUND);
  low->solid = false;
  low->skip = 0xFF & ~(1 << F_PY);
  static const struct {
    float x0, z0, x1, z1, top;
    uint8_t skip;
  } far_[] = {
    { -79, -100, -45, 20, 60, 1 << F_NX | 1 << F_PZ },   { 128, -130, 158, 10, 70, 1 << F_PX | 1 << F_PZ },
    { -40, -215, 130, -166, 85, 1 << F_NZ },             { -80, -178, -48, -112, 52, 1 << F_NX | 1 << F_NZ },
    { 56, -84, 92, -62, 44, 1 << F_PZ },                 { 98, -88, 122, -66, 56, 1 << F_PZ },
    { 58, -160, 84, -140, 48, 1 << F_NZ },               { 92, -162, 122, -142, 58, 1 << F_NZ },
  };
  for (int i = 0; i < (int)(sizeof far_ / sizeof far_[0]); i++) {
    Box *b = tower(far_[i].x0, far_[i].z0, far_[i].x1, far_[i].z1, -25, far_[i].top, M_FAR, 0.96f, 0.97f, 0.96f);
    b->skip = (uint8_t)(far_[i].skip | 1 << F_NY);
  }
  // Heating plant chimney.
  tube(V3(64, -25, -76), V3(64, 62, -76), 3.2f, 1.9f, 10, T_REDWHITE, V3(0.8f, 0.8f, 0.8f), false);
}

void map_build(void)
{
  level_legacy_state();
  memcpy(train_door, V3(104.0f, 34.5f, -114.2f), sizeof train_door);
  observer_count = (int)(sizeof legacy_observers / sizeof legacy_observers[0]);
  memcpy(observer_start, legacy_observers, sizeof legacy_observers);
  route_count = (int)(sizeof legacy_route / sizeof legacy_route[0]);
  memcpy(route, legacy_route, sizeof legacy_route);
  cp_count = pickup_count = 0;
  build_hall();
  build_bridge();
  build_magnit();
  build_way();
  build_yard();
  build_scaffold();
  build_roof();
  build_plateau();
  build_platform();
  build_far();
  (void)way_board;
}
