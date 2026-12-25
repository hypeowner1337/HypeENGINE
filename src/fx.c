// Effects: extinguisher jet, dust, sparks, splinters, motes in the air, lamp
// halos and shafts of light. All of it is quads that face the camera.
#include "world.h"

enum { P_SMOKE, P_LIGHT, P_CHIP };

typedef struct {
  float pos[3], vel[3];
  float life, span;   // seconds left, seconds in all
  float size, grow;   // half size, metres; growth per second
  float drag, gravity;
  float angle, spin;
  float color[3], alpha;
  float floor;        // height it cannot fall through
  uint8_t kind, tex;
  bool jet;           // hits floors and walls, and spreads along them
} Part;

#define MAX_PARTS 900
static Part parts[MAX_PARTS];
static int part_count;
static uint32_t seed = 1;
static float jet_debt, jet_time, jet_from[3], jet_dir[3], jet_color[3];

#define MOTES 90
static float motes[MOTES][4]; // place in a box that wraps round the eye; phase
static float in_room;         // 1 indoors, 0 under the sky

static float rnd(void) // 0..1
{
  seed = seed * 1664525u + 1013904223u;
  return (float)(seed >> 8) / 16777216.0f;
}
static float rnd2(void) { return rnd() * 2.0f - 1.0f; }

void fx_reset(void)
{
  part_count = 0;
  jet_debt = jet_time = 0.0f;
  for (int i = 0; i < MOTES; i++) {
    for (int k = 0; k < 3; k++)
      motes[i][k] = rnd();
    motes[i][3] = rnd() * 6.28f;
  }
}

int fx_count(void) { return part_count; }

static Part *spawn(int kind, int tex, const float pos[3], const float vel[3], float span, float size, float grow,
                   const float color[3], float alpha)
{
  static Part spare;
  Part *p = part_count < MAX_PARTS ? &parts[part_count++] : &spare;
  *p = (Part){ .life = span, .span = span, .size = size, .grow = grow, .alpha = alpha, .floor = -1000.0f,
               .kind = (uint8_t)kind, .tex = (uint8_t)tex, .angle = rnd() * 6.28f, .spin = rnd2() * 1.2f, .drag = 1.5f };
  memcpy(p->pos, pos, sizeof p->pos);
  memcpy(p->vel, vel, sizeof p->vel);
  memcpy(p->color, color, sizeof p->color);
  return p;
}

static void dust(const float at[3], const float vel[3], float span, float size, float grow, float alpha)
{
  float l[3], c[3];
  world_light(at, l);
  static const float grey[3] = { 0.80f, 0.76f, 0.70f };
  for (int k = 0; k < 3; k++)
    c[k] = grey[k] * fminf(l[k], 1.3f);
  spawn(P_SMOKE, rnd() < 0.5f ? T_PUFF : T_PUFF2, at, vel, span, size, grow, c, alpha);
}

// Crumbs of concrete or wood: textured, tumbling, bouncing once or twice.
static void chips(const float at[3], const float push[3], int n, int tex, float speed, float size, const float t[3])
{
  float l[3], c[3];
  world_light(at, l);
  for (int k = 0; k < 3; k++)
    c[k] = t[k] * fminf(l[k], 1.3f);
  for (int i = 0; i < n; i++) {
    float v[3] = { push[0] + rnd2() * speed, push[1] + rnd() * speed * 1.2f, push[2] + rnd2() * speed };
    Part *p = spawn(P_CHIP, tex, at, v, 1.0f + rnd() * 0.9f, size * (0.5f + rnd()), 0.0f, c, 1.0f);
    p->gravity = 13.0f;
    p->drag = 0.4f;
    p->spin = rnd2() * 14.0f;
    p->floor = world_floor(V3(at[0], at[1] + 0.4f, at[2]), 6.0f) + 0.03f;
  }
}

static void sparks(const float at[3], const float push[3], int n, float speed)
{
  for (int i = 0; i < n; i++) {
    float v[3] = { push[0] + rnd2() * speed, push[1] + rnd2() * speed * 0.8f + 0.8f, push[2] + rnd2() * speed };
    float heat = rnd();
    Part *p = spawn(P_LIGHT, T_SPARK, at, v, 0.25f + rnd() * 0.45f, 0.012f, 0.0f, V3(1.6f, 0.75f + 0.6f * heat, 0.25f + 0.5f * heat), 1.0f);
    p->gravity = 12.0f;
    p->drag = 0.8f;
    p->floor = world_floor(V3(at[0], at[1] + 0.3f, at[2]), 6.0f) + 0.02f;
  }
}

void fx_jet(const float nozzle[3], const float dir[3], const float vel[3], float dt)
{
  float l[3];
  world_light(nozzle, l);
  float c[3] = { fminf(l[0], 1.0f) * 0.80f + 0.26f, fminf(l[1], 1.0f) * 0.80f + 0.28f, fminf(l[2], 1.0f) * 0.80f + 0.31f };
  jet_time = 0.10f;
  memcpy(jet_from, nozzle, sizeof jet_from);
  memcpy(jet_dir, dir, sizeof jet_dir);
  memcpy(jet_color, c, sizeof jet_color);
  jet_debt += dt * 130.0f;
  while (jet_debt >= 1.0f) {
    jet_debt -= 1.0f;
    float back = jet_debt / 130.0f, speed = 9.0f + rnd() * 4.5f, v[3], at[3]; // evenly spaced however long the frame
    for (int k = 0; k < 3; k++) {
      v[k] = dir[k] * speed + rnd2() * 0.95f + vel[k] * 0.8f;
      at[k] = nozzle[k] + v[k] * back;
    }
    Part *p = spawn(P_SMOKE, rnd() < 0.5f ? T_PUFF : T_PUFF2, at, v, 0.8f + rnd() * 0.9f, 0.045f, 0.80f + rnd() * 0.5f, c, 0.80f);
    p->drag = 2.9f;
    p->gravity = 1.1f;
    p->jet = true;
  }
}

void fx_steps(const float feet[3])
{
  for (int i = 0; i < 2; i++)
    dust(V3(feet[0] + rnd2() * 0.12f, feet[1] + 0.05f, feet[2] + rnd2() * 0.12f), V3(rnd2() * 0.35f, 0.25f, rnd2() * 0.35f), 0.7f, 0.07f,
         0.28f, 0.20f);
}

void fx_land(const float feet[3], float strength)
{
  int n = 7 + (int)(strength * 12.0f);
  for (int i = 0; i < n; i++) {
    float a = 6.2831853f * ((float)i + rnd() * 0.6f) / (float)n, s = 2.6f + strength * 2.6f;
    dust(V3(feet[0] + sinf(a) * 0.25f, feet[1] + 0.06f, feet[2] + cosf(a) * 0.25f), V3(sinf(a) * s, 0.35f + rnd() * 0.5f, cosf(a) * s),
         0.8f + 0.5f * strength, 0.12f, 0.55f + 0.35f * strength, 0.36f + 0.28f * strength);
  }
  if (strength > 0.5f)
    chips(feet, V3(0, 0.5f, 0), 6, T_RUBBLE, 1.4f, 0.03f, V3(1, 1, 1));
}

void fx_strike(const float at[3], const float normal[3], const float eye[3], const float ride[3])
{
  float p[3], push[3];
  for (int k = 0; k < 3; k++) {
    p[k] = at[k] + normal[k] * 0.05f;
    push[k] = normal[k] * 2.2f + ride[k] * 0.75f; // keeps up with the leap, so it is seen
  }
  sparks(p, push, 22, 2.6f);
  chips(p, push, 9, T_RUBBLE, 1.8f, 0.035f, V3(1, 1, 1));
  for (int i = 0; i < 8; i++)
    dust(p, V3(push[0] * 0.6f + rnd2() * 0.8f, push[1] * 0.6f + rnd() * 0.5f, push[2] * 0.6f + rnd2() * 0.8f), 0.55f + rnd() * 0.5f, 0.06f,
         0.55f, 0.42f);
  float toward[3] = { eye[0] - at[0], eye[1] - at[1], eye[2] - at[2] };
  norm3(toward);
  for (int k = 0; k < 3; k++)
    p[k] += toward[k] * 0.08f;
  Part *f = spawn(P_LIGHT, T_GLOW, p, V3(0, 0, 0), 0.10f, 0.30f, 1.2f, V3(1.4f, 1.05f, 0.6f), 0.9f);
  f->spin = 0.0f;
}

void fx_splinters(const float center[3], const float push[3])
{
  for (int i = 0; i < 6; i++) {
    float at[3] = { center[0], center[1] + rnd2() * 0.9f, center[2] + rnd2() * 0.8f };
    chips(at, V3(push[0] * 1.05f, 2.0f, push[2] * 1.05f), 9, T_WOOD, 3.2f, 0.10f, V3(1.05f, 1.0f, 0.9f));
    for (int j = 0; j < 4; j++)
      dust(at, V3(push[0] * (0.5f + 0.7f * rnd()) + rnd2(), rnd() * 1.1f, push[2] * 0.8f + rnd2() * 1.6f), 1.0f + rnd() * 0.8f, 0.20f, 0.85f, 0.50f);
  }
}

void fx_spark_shower(const float at[3])
{
  sparks(at, V3(0, -0.4f, 0), 12, 1.4f);
  Part *f = spawn(P_LIGHT, T_GLOW, at, V3(0, 0, 0), 0.12f, 0.45f, 0.0f, V3(0.8f, 1.0f, 1.3f), 0.8f);
  f->spin = 0.0f;
}

void fx_pickup(const float at[3])
{
  for (int i = 0; i < 18; i++) {
    float a = 6.2831853f * (float)i / 18.0f;
    Part *p = spawn(P_LIGHT, T_GLOW, at, V3(sinf(a) * 1.9f, 0.5f + rnd() * 0.8f, cosf(a) * 1.9f), 0.45f + rnd() * 0.2f, 0.05f, -0.06f,
                    V3(1.2f, 0.85f, 0.35f), 0.9f);
    p->drag = 2.5f;
  }
  spawn(P_LIGHT, T_GLOW, at, V3(0, 0, 0), 0.25f, 0.5f, 2.0f, V3(0.9f, 0.7f, 0.4f), 0.6f)->spin = 0.0f;
}

void fx_step(const View *v, float dt, bool indoors)
{
  in_room += ((indoors ? 1.0f : 0.0f) - in_room) * clampf(dt * 1.5f, 0.0f, 1.0f);
  if (jet_time > 0.0f)
    jet_time -= dt;
  for (int i = 0; i < part_count;) {
    Part *p = &parts[i];
    p->life -= dt;
    if (p->life <= 0.0f) {
      *p = parts[--part_count];
      continue;
    }
    float keep = clampf(1.0f - p->drag * dt, 0.0f, 1.0f);
    for (int k = 0; k < 3; k++)
      p->vel[k] *= keep;
    p->vel[1] -= p->gravity * dt;
    float next[3] = { p->pos[0] + p->vel[0] * dt, p->pos[1] + p->vel[1] * dt, p->pos[2] + p->vel[2] * dt };
    if (p->jet && world_blocked(next)) {
      // Splash: what drove into the surface now runs along it.
      float floor = world_floor(V3(p->pos[0], p->pos[1] + 0.1f, p->pos[2]), 1.0f);
      if (floor > -999.0f) {
        float into = fabsf(p->vel[1]), a = rnd() * 6.2831853f;
        p->vel[0] = p->vel[0] * 0.6f + sinf(a) * into * 0.55f;
        p->vel[2] = p->vel[2] * 0.6f + cosf(a) * into * 0.55f;
        p->vel[1] = 0.25f;
        p->gravity = -0.12f;
        next[1] = fmaxf(p->pos[1], floor + 0.05f);
      } else {
        for (int k = 0; k < 3; k++)
          p->vel[k] *= -0.15f;
        p->vel[1] += 0.4f;
        memcpy(next, p->pos, sizeof next);
      }
      p->jet = false;
    }
    if (next[1] < p->floor) {
      next[1] = p->floor;
      p->vel[1] *= -0.35f;
      p->vel[0] *= 0.6f;
      p->vel[2] *= 0.6f;
      p->spin *= 0.4f;
    }
    memcpy(p->pos, next, sizeof next);
    p->size = fmaxf(p->size + p->grow * dt, 0.004f);
    p->grow *= clampf(1.0f - 1.1f * dt, 0.0f, 1.0f);
    p->angle += p->spin * dt;
    i++;
  }
  // Motes ride the air: a box of them wraps round the eye.
  for (int i = 0; i < MOTES; i++) {
    float s = in_room > 0.5f ? 0.02f : 0.11f;
    motes[i][3] += dt;
    motes[i][0] += (sinf(motes[i][3] * 0.7f) * 0.3f + (in_room > 0.5f ? 0.0f : 0.8f)) * s * dt;
    motes[i][1] -= (0.35f + 0.3f * sinf(motes[i][3])) * s * dt;
    motes[i][2] += cosf(motes[i][3] * 0.5f) * 0.4f * s * dt;
  }
  (void)v;
}

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------
static void sprite(Quads *q, const float c[3], const float a[3], const float b[3], const float normal[3], int tex, const float color[4])
{
  float quad[4][3];
  for (int k = 0; k < 3; k++) {
    quad[0][k] = c[k] - a[k] - b[k];
    quad[1][k] = c[k] + a[k] - b[k];
    quad[2][k] = c[k] + a[k] + b[k];
    quad[3][k] = c[k] - a[k] + b[k];
  }
  quad_flat(q, quad, normal, tex, color);
}

static void facing(Quads *q, const View *v, const float c[3], float size, float angle, const float normal[3], int tex, const float color[4])
{
  float a[3], b[3], cs = cosf(angle) * size, sn = sinf(angle) * size;
  for (int k = 0; k < 3; k++) {
    a[k] = v->right[k] * cs + v->up[k] * sn;
    b[k] = v->up[k] * cs - v->right[k] * sn;
  }
  sprite(q, c, a, b, normal, tex, color);
}

static float ahead(const View *v, const float p[3])
{
  return (p[0] - v->eye[0]) * v->fwd[0] + (p[1] - v->eye[1]) * v->fwd[1] + (p[2] - v->eye[2]) * v->fwd[2];
}

static void draw_lamps(Quads *q, const View *v, float time)
{
  for (int i = 0; i < lamp_count; i++) {
    const Lamp *l = &lamps[i];
    float d = ahead(v, l->pos);
    if (d < 0.5f || d > 75.0f || !view_sees(V3(l->pos[0] - 1, l->pos[1] - 5, l->pos[2] - 1), V3(l->pos[0] + 1, l->pos[1] + 1, l->pos[2] + 1)))
      continue;
    float power = 1.0f;
    if (l->flicker) {
      int t = (int)(time * 14.0f);
      power = hash2(t, i, 77) < 60 ? 0.25f : 1.0f;
    }
    float near = clampf((d - 0.5f) / 2.0f, 0.0f, 1.0f);
    // Pulled towards the eye, so the lamp's own housing does not cut the halo.
    float at[3], to[3] = { v->eye[0] - l->pos[0], v->eye[1] - l->pos[1], v->eye[2] - l->pos[2] };
    norm3(to);
    for (int k = 0; k < 3; k++)
      at[k] = l->pos[k] + to[k] * 0.35f;
    float wide[4] = { l->color[0], l->color[1], l->color[2], 0.36f * power * near };
    facing(q, v, at, 0.55f + 0.055f * l->radius, 0.0f, N_GLOW, T_GLOW, wide);
    float core[4] = { l->color[0] * 0.7f + 0.5f, l->color[1] * 0.7f + 0.5f, l->color[2] * 0.7f + 0.5f, 0.45f * power * near };
    facing(q, v, at, 0.16f, 0.0f, N_GLOW, T_GLOW, core);
    if (!l->shaft)
      continue;
    // The shaft stands upright and turns to the viewer.
    float h = l->pos[1] - l->shaft_y, w = h * 0.42f;
    float side[3] = { v->right[0] * w, 0, v->right[2] * w }, up[3] = { 0, h * 0.5f, 0 };
    float mid[3] = { l->pos[0], l->pos[1] - h * 0.5f, l->pos[2] };
    float beam[4] = { l->color[0], l->color[1], l->color[2], 0.15f * power * clampf((d - 1.0f) / 5.0f, 0.0f, 1.0f) };
    sprite(q, mid, side, up, N_GLOW, T_SHAFT, beam);
  }
}

// The dense core of the jet: a few shivering tongues from the horn.
static void draw_jet(Quads *q, const View *v, float time)
{
  if (jet_time <= 0.0f)
    return;
  float to[3], side[3], c[4] = { jet_color[0] * 1.08f, jet_color[1] * 1.08f, jet_color[2] * 1.08f, 0 };
  for (int k = 0; k < 3; k++)
    to[k] = jet_from[k] - v->eye[k];
  cross3(jet_dir, to, side);
  norm3(side);
  for (int i = 0; i < 4; i++) {
    float shake = sinf(time * (83.0f + 17.0f * (float)i) + (float)i * 2.0f), len = 0.75f + 0.45f * (float)i + 0.12f * shake;
    float w = 0.16f + 0.10f * (float)i, a[3], b[3], mid[3];
    for (int k = 0; k < 3; k++) {
      float d = jet_dir[k] + side[k] * 0.05f * shake;
      a[k] = side[k] * w;
      b[k] = -d * len * 0.5f; // the bright end of the picture sits at the horn
      mid[k] = jet_from[k] - b[k];
    }
    c[3] = clampf(jet_time * 12.0f, 0.0f, 1.0f) * (0.85f - 0.14f * (float)i);
    sprite(q, mid, a, b, N_DECAL, T_SHAFT, c);
  }
}

static void draw_motes(Quads *q, const View *v)
{
  float l[3];
  world_light(v->eye, l);
  const float span = 9.0f;
  for (int i = 0; i < MOTES; i++) {
    float p[3];
    for (int k = 0; k < 3; k++) {
      float rel = motes[i][k] * span - v->eye[k];
      rel -= floorf(rel / span + 0.5f) * span;
      p[k] = v->eye[k] + rel;
    }
    float d = ahead(v, p);
    if (d < 0.35f)
      continue;
    float fade = clampf((4.5f - d) / 2.0f, 0.0f, 1.0f) * clampf(d - 0.35f, 0.0f, 1.0f);
    float twinkle = 0.6f + 0.4f * sinf(motes[i][3] * 2.3f);
    float c[4] = { l[0] * 1.1f, l[1] * 1.02f, l[2] * 0.92f, fade * twinkle * (0.32f + 0.18f * in_room) };
    if (c[3] > 0.01f)
      facing(q, v, p, 0.0075f + 0.002f * d, 0.0f, N_GLOW, T_GLOW, c);
  }
}

// Carrier bags on the wind, out on the bridge, in the yard and on the roofs.
static void draw_bags(Quads *q, const View *v, float time)
{
  static const float home[4][3] = { { 6, 7, -66 }, { 34, 13, -106 }, { 58, 34, -108 }, { 80, 37, -100 } };
  for (int i = 0; i < 4; i++) {
    float t = time * 0.23f + (float)i * 1.7f;
    float p[3] = { home[i][0] + 5.0f * sinf(t * 1.3f), home[i][1] + 1.2f * sinf(t * 2.1f) + 0.5f * sinf(t * 5.0f), home[i][2] + 4.0f * cosf(t) };
    float l[3], d = ahead(v, p);
    if (d < 0.6f || d > 45.0f || world_blocked(p))
      continue;
    world_light(p, l);
    float c[4] = { l[0], l[1], l[2], 0.95f };
    facing(q, v, p, 0.21f, sinf(t * 7.0f) * 1.1f + t * 1.5f, N_DECAL, T_BAG, c);
  }
}

void fx_draw(Quads *q, const View *v, float time)
{
  static float key[MAX_PARTS];
  static uint16_t order[MAX_PARTS];
  draw_lamps(q, v, time);
  draw_bags(q, v, time);
  // Smoke must go far to near.
  int n = 0;
  for (int i = 0; i < part_count; i++) {
    float d = ahead(v, parts[i].pos);
    if (d < 0.12f || d > 60.0f)
      continue;
    int j = n++;
    for (; j > 0 && key[j - 1] < d; j--) {
      key[j] = key[j - 1];
      order[j] = order[j - 1];
    }
    key[j] = d;
    order[j] = (uint16_t)i;
  }
  for (int i = 0; i < n; i++) {
    const Part *p = &parts[order[i]];
    float t = 1.0f - p->life / p->span, a = p->alpha;
    float c[4] = { p->color[0], p->color[1], p->color[2], 1 };
    if (p->kind == P_SMOKE) {
      // Thins as it spreads; nothing large hangs right in the player's face.
      a *= clampf(t * 14.0f, 0.0f, 1.0f) * (1.0f - t) * (1.0f - 0.35f * t);
      a *= clampf((key[i] - 0.25f) / (0.25f + p->size * 1.6f), 0.0f, 1.0f);
      c[3] = a;
      if (a > 0.008f)
        facing(q, v, p->pos, p->size, p->angle, N_DECAL, p->tex, c);
    } else if (p->kind == P_CHIP) {
      c[3] = clampf(p->life * 4.0f, 0.0f, 1.0f);
      float cs = cosf(p->angle), sn = sinf(p->angle), flat = 0.35f + 0.3f * sinf(p->angle * 1.7f), len = p->tex == T_WOOD ? 2.4f : 1.0f;
      float w[3], h[3];
      for (int k = 0; k < 3; k++) {
        w[k] = (v->right[k] * cs + v->up[k] * sn) * p->size * len;
        h[k] = (v->up[k] * cs - v->right[k] * sn) * p->size * flat;
      }
      sprite(q, p->pos, w, h, N_DECAL, p->tex, c);
    } else if (p->tex == T_SPARK) {
      // A streak along its own way.
      float dir[3] = { p->vel[0], p->vel[1], p->vel[2] }, to[3], side[3], c2[3];
      float speed = norm3(dir), len = 0.02f + speed * 0.018f;
      for (int k = 0; k < 3; k++)
        to[k] = v->eye[k] - p->pos[k];
      cross3(dir, to, side);
      norm3(side);
      for (int k = 0; k < 3; k++) {
        c2[k] = p->pos[k] - dir[k] * len;
        dir[k] *= len;
        side[k] *= p->size;
      }
      c[3] = clampf(p->life * 5.0f, 0.0f, 1.0f);
      sprite(q, c2, dir, side, N_GLOW, T_SPARK, c);
    } else {
      c[3] = a * (1.0f - t);
      facing(q, v, p->pos, p->size, p->angle, N_GLOW, p->tex, c);
    }
  }
  draw_jet(q, v, time);
  draw_motes(q, v);
}
