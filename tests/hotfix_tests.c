/* 0.5.1 regressions: exact authored seams and bounded floor collision.
 * Reduced synthetic fixtures; no copyrighted/user map is required or changed. */
#include "world.h"
#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <process.h>
#define TEST_PID() _getpid()
#else
#include <unistd.h>
#define TEST_PID() getpid()
#endif

static unsigned passed, failed;
static char path[160];
#define CHECK(name, expr) do { \
  if (expr) { passed++; printf("PASS: %s\n", name); } \
  else { failed++; fprintf(stderr, "FAIL: %s (line %d)\n", name, __LINE__); } \
} while (0)

static LevelBrush *brush(Level *l, const float lo[3], const float hi[3]) {
  LevelBrush *b = level_add_brush(l);
  if (!b) exit(2);
  memcpy(b->min, lo, sizeof b->min); memcpy(b->max, hi, sizeof b->max);
  for (int i = 0; i < 6; i++) b->tex[i] = 0;
  b->solid = b->fine = 1;
  return b;
}
static bool load(Level *l) {
  LevelError e; char message[320];
  if (!level_save(path, l, &e)) { fprintf(stderr, "fixture: %s\n", e.message); return false; }
  if (!game_init_map(path, message, sizeof message)) { fprintf(stderr, "%s\n", message); return false; }
  return true;
}
static GamePlayerState state(void) { GamePlayerState s; game_player_state(&s); return s; }
static void exact_top(void) {
  const float lo[3] = {-54.4f, -2.8f, -35.2f}, hi[3] = {-32, .8f, -17.6f};
  float n[3];
  float top = geo_top(lo, hi, LS_BOX, NULL, -50, -30, n);
  CHECK("box top returns stored upper bound bit-exactly", top == hi[1] && n[1] == 1);
  CHECK("box footprint top returns the same exact upper bound",
        geo_top_max(lo, hi, LS_BOX, NULL, -50.3f, -30.3f, -49.7f, -29.7f, NULL) == hi[1]);
  CHECK("standing on reported box top is not body penetration",
        !geo_body_touches(lo, hi, LS_BOX, NULL, V3(-50, top, -30), .3f, 1.7f));
  CHECK("one-ULP contact at a flat floor is not treated as a wall",
        !geo_body_touches(lo, hi, LS_BOX, NULL, V3(-50, nextafterf(hi[1], -INFINITY), -30), .3f, 1.7f));
  CHECK("actual flat-floor penetration is still solid",
        geo_body_touches(lo, hi, LS_BOX, NULL, V3(-50, hi[1] - .001f, -30), .3f, 1.7f));
  CHECK("ramp high endpoint preserves stored height without cancellation",
        geo_top(lo, hi, LS_RAMP_XP, NULL, hi[0], -30, NULL) == hi[1]);
}
static void exact_mesh(void) {
  Level l; level_init(&l); level_add_entity(&l, LE_SPAWN);
  const float lo[3] = {6.4f, -2.8f, -3.2f}, hi[3] = {8, .8f, 0};
  brush(&l, lo, hi);
  bool built = world_build_level(&l);
  CHECK("off-grid authored box builds", built);
  GameMesh mesh; game_world_mesh(&mesh);
  float mn[3] = {FLT_MAX, FLT_MAX, FLT_MAX}, mx[3] = {-FLT_MAX, -FLT_MAX, -FLT_MAX};
  for (uint32_t i = 0; i < mesh.vert_count; i++) for (int k = 0; k < 3; k++) {
    mn[k] = fminf(mn[k], mesh.verts[i].pos[k]); mx[k] = fmaxf(mx[k], mesh.verts[i].pos[k]);
  }
  bool exact = built && mesh.vert_count > 0;
  for (int k = 0; k < 3; k++) exact &= fabsf(mn[k] - lo[k]) < .000002f && fabsf(mx[k] - hi[k]) < .000002f;
  CHECK("PMAP box mesh has no render-only snap or growth", exact);
  level_free(&l);

  level_init(&l); level_add_entity(&l, LE_SPAWN);
  LevelBrush *a = brush(&l, V3(4.8f, -2.8f, -3.2f), V3(6.4f, .8f, 0));
  a->skip = 59; /* top only */
  LevelBrush *b = brush(&l, V3(6.4f, -2.8f, -3.2f), V3(8, .8f, 0));
  LevelConvex *poly = level_add_convex(&l, b->id);
  CHECK("mixed Box/Convex seam fixture is valid", poly && poly_from_brush(b, poly));
  if (poly) { poly->brush_id = b->id; b->shape = LS_CONVEX; }
  built = world_build_level(&l); game_world_mesh(&mesh);
  bool flat = built, edge = built; unsigned tops = 0, edges = 0;
  for (uint32_t i = 0; i < mesh.vert_count; i++) {
    const GameVertex *v = &mesh.verts[i];
    if (v->normal[1] > .99f) { tops++; flat &= fabsf(v->pos[1] - .8f) < .000002f; }
    if (fabsf(v->pos[0] - 6.4f) < .03f) { edges++; edge &= fabsf(v->pos[0] - 6.4f) < .000002f; }
  }
  CHECK("Box and Convex share the exact same top plane", flat && tops > 0);
  CHECK("Box and Convex keep their shared off-grid edge", edge && edges > 0);
  level_free(&l);

  level_init(&l); level_add_entity(&l, LE_SPAWN);
  a = brush(&l, V3(0, 0, 0), V3(3, 3, 1)); a->skip = 47; /* +Z only */
  b = brush(&l, V3(.01f, -1, 1), V3(2.99f, 4, 2)); b->skip = 47;
  built = world_build_level(&l); game_world_mesh(&mesh);
  bool retained = false;
  for (uint32_t i = 0; i < mesh.vert_count; i++)
    if (mesh.verts[i].normal[2] > .99f && fabsf(mesh.verts[i].pos[2] - 1) < .004f) retained = true;
  CHECK("occlusion cannot erase a panel with exposed border strips", built && retained);
  level_free(&l);

  level_init(&l); level_add_entity(&l, LE_SPAWN);
  a = brush(&l, V3(0, 0, 0), V3(3, 3, 1)); a->skip = 47;
  b = brush(&l, V3(-1, -1, -1), V3(4, 4, 2)); b->skip = 63;
  built = world_build_level(&l); game_world_mesh(&mesh); retained = false;
  for (uint32_t i = 0; i < mesh.vert_count; i++)
    if (mesh.verts[i].normal[2] > .99f && fabsf(mesh.verts[i].pos[2] - 1) < .004f) retained = true;
  CHECK("a brush with skipped faces cannot occlude a visible authored panel", built && retained);
  level_free(&l);
}
static void transform(float p[3], int axis, int sign) {
  if (axis == 0) { float t = p[0]; p[0] = p[2]; p[2] = t; }
  p[0] *= sign; p[2] *= sign;
}
static void transformed_brush(Level *l, const float low[3], const float high[3], int axis, int sign) {
  float a[3], b[3], lo[3], hi[3]; memcpy(a, low, sizeof a); memcpy(b, high, sizeof b);
  transform(a, axis, sign); transform(b, axis, sign);
  for (int k = 0; k < 3; k++) { lo[k] = fminf(a[k], b[k]); hi[k] = fmaxf(a[k], b[k]); }
  brush(l, lo, hi);
}
static void floor_transition(void) {
  static const int rates[] = {30, 60, 120};
  for (int axis = 0; axis < 2; axis++) for (int sign = -1; sign <= 1; sign += 2) {
    Level l; level_init(&l); l.kill_y = -20;
    transformed_brush(&l, V3(-51.2f, 0, -44.8f), V3(-48, .8f, -35.2f), axis, sign);
    transformed_brush(&l, V3(-54.4f, -2.8f, -35.2f), V3(-32, .8f, -17.6f), axis, sign);
    LevelEntity *spawn = level_add_entity(&l, LE_SPAWN);
    memcpy(spawn->pos, V3(-50, .8f, -36.5f), sizeof spawn->pos); transform(spawn->pos, axis, sign);
    spawn->yaw = axis == 0 ? sign * (float)M_PI / 2 : sign > 0 ? (float)M_PI : 0;
    CHECK("reduced large-floor seam loads", load(&l));
    for (unsigned r = 0; r < sizeof rates / sizeof rates[0]; r++) {
      game_reset_run(); GamePlayerState before = state(); bool bounded = true, grounded = true;
      int rate = rates[r]; float dt = 1.f / rate;
      for (int t = 0; t < rate * 2; t++) {
        game_step(&(GameInput){.move_y = 1}, dt); GamePlayerState after = state();
        float horizontal = hypotf(after.pos[0] - before.pos[0], after.pos[2] - before.pos[2]);
        bounded &= horizontal <= 5.4f * dt + .002f && after.deaths == 0;
        if (t > 3) grounded &= after.grounded && fabsf(after.pos[1] - .8f) < .00001f;
        before = after;
      }
      float progress = sign * (before.pos[axis == 0 ? 0 : 2] - spawn->pos[axis == 0 ? 0 : 2]);
      char label[160]; snprintf(label, sizeof label, "floor seam %c%c at %d Hz: bounded, grounded, progress, no deaths", sign > 0 ? '+' : '-', axis == 0 ? 'X' : 'Z', rate);
      CHECK(label, bounded && grounded && progress > 5);
    }
    level_free(&l);
  }
  Level l; level_init(&l); level_add_entity(&l, LE_SPAWN);
  brush(&l, V3(-54.4f, -2.8f, -35.2f), V3(-32, .8f, -17.6f));
  CHECK("small initial penetration fixture loads", load(&l));
  game_debug_set_pose(-50, .799f, -30, (float)M_PI, 0);
  GamePlayerState before = state(); game_step(&(GameInput){.move_y = 1}, 1.f / 30); GamePlayerState after = state();
  CHECK("pre-existing overlap cannot eject player to a remote box edge",
        hypotf(after.pos[0] - before.pos[0], after.pos[2] - before.pos[2]) < .2f && after.deaths == 0);
  CHECK("small initial floor penetration recovers to exact support height", after.pos[1] == .8f);
  level_free(&l);
}
int main(void) {
  snprintf(path, sizeof path, "hotfix-test-%lu.pmap", (unsigned long)TEST_PID());
  exact_top(); exact_mesh(); floor_transition(); remove(path);
  printf("hotfix checks: %u passed, %u failed\n", passed, failed);
  return failed ? 1 : 0;
}
