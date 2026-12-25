/* Lighting acceptance is deliberately independent of every authored map.
 * --write-demo creates ONE new self-contained example, refuses existing output. */
#include "model.h"
#include "world.h"
#include <stdio.h>
#include <stdlib.h>

static unsigned passed, failed;
#define CHECK(name, condition) do { bool ok_ = (condition); printf("%s: %s\n", ok_ ? "PASS" : "FAIL", name); passed += ok_; failed += !ok_; } while (0)
static LevelEntity *sun_of(Level *l) { return (LevelEntity *)lighting_sun(l); }
static LevelBrush *box(Level *l, const char *name, const float lo[3], const float hi[3], int material)
{
  LevelBrush *b = level_add_brush(l); if (!b) return NULL;
  snprintf(b->name, sizeof b->name, "%s", name); memcpy(b->min, lo, sizeof b->min); memcpy(b->max, hi, sizeof b->max);
  for (int k = 0; k < 6; k++) b->tex[k] = (uint16_t)material;
  return b;
}
static void setup(Level *l)
{
  level_init(l); strcpy(l->name, "Independent lighting acceptance");
  level_add_entity(l, LE_SPAWN)->pos[2] = 4;
  box(l, "Receiver floor", V3(-6, -.25f, -6), V3(6, 0, 6), 5);
  LevelEntity *sun = level_add_entity(l, LE_SUN);
  memcpy(sun->pos, V3(-3, 6, 3), sizeof sun->pos); memcpy(sun->direction, V3(0, -1, 0), sizeof sun->direction);
  memcpy(sun->color, WHITE, sizeof sun->color); sun->intensity = .9f;
  memcpy(l->ambient_color, WHITE, sizeof l->ambient_color); l->ambient_intensity = .12f; l->lightmap_scale = .25f;
}
static bool bake(Level *l)
{
  char msg[512]; LevelBake *b = NULL;
  bool ok = lighting_bake(l, &b, NULL, NULL, msg, sizeof msg);
  if (!ok) fprintf(stderr, "BAKE ERROR: %s\n", msg);
  if (ok) { lighting_bake_release(l->bake); l->bake = b; }
  return ok;
}
/* Barycentric interpolation of the actual render triangles and light UVs. */
static bool floor_light(const Level *l, float x, float z, float out[3])
{
  LightMesh mesh; world_light_mesh(&mesh);
  static const int indices[2][3] = {{0, 1, 2}, {0, 2, 3}};
  for (uint32_t q = 0; q < mesh.quad_count; q++) {
    const GameVertex *v = mesh.vertices + q * 4;
    if (v[0].normal[1] < .99f || fabsf(v[0].pos[1]) > .0001f) continue;
    for (int t = 0; t < 2; t++) {
      const GameVertex *a = v + indices[t][0], *b = v + indices[t][1], *c = v + indices[t][2];
      float dx = x - a->pos[0], dz = z - a->pos[2], bx = b->pos[0] - a->pos[0], bz = b->pos[2] - a->pos[2];
      float cx = c->pos[0] - a->pos[0], cz = c->pos[2] - a->pos[2], det = bx * cz - cx * bz;
      if (fabsf(det) < 1e-8f) continue;
      float u = (dx * cz - cx * dz) / det, w = (bx * dz - dx * bz) / det;
      if (u < -1e-5f || w < -1e-5f || u + w > 1.00001f) continue;
      float lu = a->light_uv[0] * (1 - u - w) + b->light_uv[0] * u + c->light_uv[0] * w;
      float lv = a->light_uv[1] * (1 - u - w) + b->light_uv[1] * u + c->light_uv[1] * w;
      if (lu <= 0 || lv <= 0) return false;
      lighting_sample(l->bake, lu, lv, out); return true;
    }
  }
  return false;
}
static bool roundtrip(const Level *l, Level *copy)
{
  FILE *f = tmpfile(); if (!f) return false;
  LevelError e; bool ok = level_write(f, l, &e); rewind(f);
  if (ok) ok = level_read(f, copy, &e);
  fclose(f); if (!ok) fprintf(stderr, "ROUNDTRIP: %s\n", e.message); return ok;
}
static bool parse(const char *s, Level *l)
{
  FILE *f = tmpfile(); if (!f) return false;
  fputs(s, f); rewind(f); LevelError e; bool ok = level_read(f, l, &e); fclose(f); return ok;
}
static bool cancel(void *context, const char *phase, uint32_t done, uint32_t total)
{
  (void)total; const char *stop = context;
  return strcmp(phase, stop) || (strcmp(stop, "Luxels") == 0 && done < 10);
}
static void shadow_tests(void)
{
  Level l; setup(&l);
  box(&l, "Thin overhead slab (4cm)", V3(-1, 2, -1), V3(1, 2.04f, 1), 5);
  CHECK("independent scene passes shared schema", level_validate(&l, NULL));
  CHECK("real lightmap bake succeeds", bake(&l) && lighting_current(&l) && lighting_bake_valid(l.bake));
  CHECK("world attaches saved bake, not heuristic vertex light", world_build_level(&l) && game_lightmap_pixels(NULL, NULL) == l.bake->pixels);
  float shade[3] = {0}, lit[3] = {0};
  CHECK("floor lightmap coordinates are present", floor_light(&l, .13f, .17f, shade) && floor_light(&l, 3.1f, .17f, lit));
  printf("MEASURE: 4cm slab shadow %.5f / exposed %.5f\n", (double)shade[0], (double)lit[0]);
  CHECK("a thin slab casts a genuine occlusion shadow", shade[0] < .15f && lit[0] > .95f && lit[0] > shade[0] * 6);
  float uv[2], edge_a[3], edge_b[3]; lighting_chart_uv(l.bake, 0, 0, uv);
  const LightChart *chart = &l.bake->charts[0];
  lighting_sample(l.bake, uv[0], uv[1], edge_a);
  lighting_sample(l.bake, (chart->x + .5f) / l.bake->width, uv[1], edge_b);
  CHECK("one-luxel chart gutter dilates the same edge value", !memcmp(edge_a, edge_b, sizeof edge_a));
  Level copy; level_init(&copy);
  CHECK("PMAP4 roundtrip keeps self-contained bake current", roundtrip(&l, &copy) && lighting_current(&copy));
  CHECK("roundtrip pixels/charts are byte-identical", copy.bake && copy.bake->width == l.bake->width &&
    !memcmp(copy.bake->pixels, l.bake->pixels, (size_t)l.bake->width * l.bake->height * 4) &&
    !memcmp(copy.bake->charts, l.bake->charts, (size_t)l.bake->quad_count * sizeof(LightChart)));
  CHECK("reloaded bake is actually consumed by runtime mesher", world_build_level(&copy) && game_lightmap_pixels(NULL, NULL) == copy.bake->pixels);
  level_free(&copy);
  LevelBake *old = l.bake, *result = (LevelBake *)(uintptr_t)1; char msg[256];
  CHECK("cancel at mesh stage leaves old bake untouched", !lighting_bake(&l, &result, cancel, "Mesh", msg, sizeof msg) && !result && l.bake == old && strstr(msg, "cancelled"));
  CHECK("cancel during triangle collection is transactional", !lighting_bake(&l, &result, cancel, "Triangles", msg, sizeof msg) && !result && l.bake == old);
  CHECK("cancel during BVH is transactional", !lighting_bake(&l, &result, cancel, "BVH", msg, sizeof msg) && !result && l.bake == old);
  CHECK("cancel during luxel loop is transactional", !lighting_bake(&l, &result, cancel, "Luxels", msg, sizeof msg) && !result && l.bake == old);
  LevelBake *repeat = NULL;
  CHECK("rebake succeeds deterministically", lighting_bake(&l, &repeat, NULL, NULL, msg, sizeof msg) && repeat &&
    repeat->input_signature == old->input_signature && repeat->mesh_signature == old->mesh_signature &&
    repeat->width == old->width && repeat->height == old->height && !memcmp(repeat->pixels, old->pixels, (size_t)old->width * old->height * 4));
  lighting_bake_release(repeat);
  l.bake->mesh_signature ^= 1;
  CHECK("topology mismatch never applies the wrong atlas", world_build_level(&l) && !game_lightmap_pixels(NULL, NULL));
  l.bake->mesh_signature ^= 1;
  sun_of(&l)->intensity = .3f;
  CHECK("light edit marks stale and runtime drops old shadow map", !lighting_current(&l) && world_build_level(&l) && !game_lightmap_pixels(NULL, NULL));
  level_init(&copy);
  CHECK("stale state survives save/load instead of pretending to be baked", roundtrip(&l, &copy) && copy.bake && !lighting_current(&copy));
  level_free(&copy); level_free(&l);
}
static void exact_geometry(void)
{
  Level l; setup(&l);
  LevelBrush *ramp = box(&l, "Wedge / not its AABB", V3(0, .02f, -1), V3(4, 4, 1), 5); ramp->shape = LS_RAMP_XP;
  LevelEntity *sun = sun_of(&l); memcpy(sun->direction, V3(-1, -1.5f, 0), sizeof sun->direction); norm3(sun->direction);
  float light[3] = {0};
  CHECK("ramp scene bakes with exact triangles", bake(&l) && world_build_level(&l) && floor_light(&l, -1, 0, light));
  CHECK("ramp empty upper AABB does not cast a false shadow", light[0] > .75f);
  level_free(&l); setup(&l);
  LevelBrush *cylinder = box(&l, "Octagonal suspended blocker", V3(-2, 1, -2), V3(2, 2, 2), 5);
  cylinder->shape = LS_CONVEX; LevelConvex *p = level_add_convex(&l, cylinder->id);
  bool made = p && poly_cylinder(p, cylinder->min, cylinder->max, 1, 8, 5);
  if (p) p->brush_id = cylinder->id;
  CHECK("convex caster uses validated closed polygon geometry", made);
  CHECK("convex scene bakes", bake(&l) && world_build_level(&l));
  float center[3] = {0}, corner[3] = {0};
  CHECK("octagonal silhouette is not an AABB shadow", floor_light(&l, 0, 0, center) && floor_light(&l, 1.82f, 1.82f, corner) && center[0] < .15f && corner[0] > .85f);
  level_free(&l); setup(&l);
  LevelBrush *moving = box(&l, "Moving train not a static caster", V3(-1, 2, -1), V3(1, 2.1f, 1), 5); moving->kind = LB_TRAIN;
  CHECK("moving geometry does not bake permanent shadows into floor", bake(&l) && world_build_level(&l) && floor_light(&l, 0, 0, light) && light[0] > .95f);
  level_free(&l); setup(&l);
  LevelBrush *hidden = box(&l, "Collision-only invisible volume", V3(-1, 2, -1), V3(1, 3, 1), 5); hidden->hidden = 1;
  CHECK("game-invisible collision brushes do not cast shadows", bake(&l) && world_build_level(&l) && floor_light(&l, 0, 0, light) && light[0] > .95f);
  level_free(&l); setup(&l);
  LevelBrush *terrain = box(&l, "Warped suspended displacement", V3(-1, 2, -1), V3(1, 3, 1), 5);
  terrain->shape = LS_DISPLACEMENT; LevelDisplacement *grid = level_add_displacement(&l, terrain->id, 2);
  for (int z = 0; z < 5; z++) for (int x = 0; x < 5; x++) grid->height[z * LEVEL_DISP_STRIDE + x] = (x == 2 && z == 2) ? .2f : .9f;
  CHECK("warped displacement uses shared triangles and casts a shadow", bake(&l) && world_build_level(&l) && floor_light(&l, 0, 0, light) && light[0] < .15f);
  level_free(&l); setup(&l);
  LevelEntity *lamp = level_add_entity(&l, LE_LIGHT); memcpy(lamp->pos, V3(0, 4, 0), sizeof lamp->pos);
  memcpy(lamp->color, V3(.9f, .1f, .1f), sizeof lamp->color); lamp->radius = 10; sun_of(&l)->intensity = 0;
  box(&l, "Lamp blocker", V3(-1, 2, -1), V3(1, 2.04f, 1), 5);
  CHECK("point lights participate in the same shadow bake", bake(&l) && world_build_level(&l) && floor_light(&l, 0, 0, center) && floor_light(&l, 3, 0, corner) && corner[0] > center[0] * 2 && corner[0] > corner[1] * 2);
  level_free(&l);
}
static void editor_and_limits(void)
{
  EdDocument d; ed_init(&d); setup(&d.level);
  CHECK("initial Sun bake for editor Undo", bake(&d.level));
  LevelBake *shared = d.level.bake; uint64_t signature = lighting_signature(&d.level);
  CHECK("geometry edit starts a shared, not 16MiB-copy, snapshot", ed_begin(&d) && shared->references >= 2);
  d.level.brushes[0].min[0] -= 1; ed_commit(&d);
  CHECK("geometry edit invalidates bake without deleting payload", !lighting_current(&d.level) && d.level.bake == shared);
  CHECK("Undo restores geometry and current bake", ed_undo(&d) && lighting_current(&d.level) && d.level.bake == shared);
  CHECK("Redo restores stale state", ed_redo(&d) && !lighting_current(&d.level));
  CHECK("second Undo restores bake again", ed_undo(&d) && lighting_signature(&d.level) == signature);
  CHECK("Sun is in Lights VisGroup", ed_group(&d, sun_of(&d.level)->id) == 2);
  uint32_t sun_id = sun_of(&d.level)->id; ed_select(&d, sun_id, false);
  CHECK("Sun duplicate and second Sun are rejected atomically", !ed_duplicate(&d) && !ed_make_entity(&d, LE_SUN, V3(0, 0, 0)) && d.level.entity_count == 2);
  CHECK("editor-only hide/lock does not stale lighting", ed_flag_object(&d, d.level.brushes[0].id, EDITOR_HIDDEN) && lighting_current(&d.level));
  CHECK("moving the Sun anchor does not change infinite light", ed_begin(&d));
  sun_of(&d.level)->pos[0] += 2; ed_commit(&d);
  CHECK("anchor change leaves bake current", lighting_current(&d.level));
  CHECK("Point At rejects an identical target", !lighting_aim(sun_of(&d.level), sun_of(&d.level)->pos));
  CHECK("Point At establishes normalized travel direction", lighting_aim(sun_of(&d.level), V3(4, 0, -3)) && fabsf(dot3(sun_of(&d.level)->direction, sun_of(&d.level)->direction) - 1) < 1e-5f && !lighting_current(&d.level));
  sun_of(&d.level)->direction[0] = 0; sun_of(&d.level)->direction[1] = -1; sun_of(&d.level)->direction[2] = 0;
  strcpy(d.level.name, "Rename only"); strcpy(d.level.entities[0].name, "Spawn rename"); d.level.fog_density = .02f;
  CHECK("metadata/fog/spawn changes do not require a lighting rebuild", lighting_current(&d.level));
  d.level.ambient_intensity += .1f;
  CHECK("Ambient change is part of persisted signature", !lighting_current(&d.level)); d.level.ambient_intensity -= .1f;
  d.level.lightmap_scale = .125f;
  CHECK("luxel scale change requires a rebake", !lighting_current(&d.level));
  LevelError e; d.level.lightmap_scale = .01f;
  CHECK("invalid lightmap density rejected", !level_validate(&d.level, &e)); d.level.lightmap_scale = .125f;
  sun_of(&d.level)->direction[1] = 0;
  CHECK("zero Sun direction rejected", !level_validate(&d.level, &e)); sun_of(&d.level)->direction[1] = -1;
  d.level.ambient_color[1] = NAN;
  CHECK("nonfinite Ambient rejected", !level_validate(&d.level, &e)); d.level.ambient_color[1] = 1;
  for (int k = 0; k < 6; k++) d.level.brushes[0].tex[k] = 200;
  d.level.brushes[0].min[0] = d.level.brushes[0].min[2] = -4096;
  d.level.brushes[0].max[0] = d.level.brushes[0].max[2] = 4096;
  char msg[256]; LevelBake *result = NULL;
  CHECK("oversize chart fails with explicit budget and preserves old bake", !lighting_bake(&d.level, &result, NULL, NULL, msg, sizeof msg) && !result && d.level.bake == shared && strstr(msg, "2048"));
  ed_free(&d);
}
static void malformed(void)
{
  Level l; setup(&l); Level old; level_init(&old); CHECK("malformed tests baseline clones", level_clone(&old, &l, true));
  char base[512] = "PANELKA_MAP 4\nspawn 1 \"spawn\" 0 0 0 0\n";
  static const char *bad[] = {
    "lighting 1 1 1 .2 .5\nlighting 1 1 1 .2 .5\n", "lighting 1 1 nan .2 .5\n",
    "sun 2 \"sun\" 0 4 0 0 0 0 1 1 1 1\n", "sun 2 \"sun\" 0 4 0 0 -1 0 1 1 1 1\nsun 3 \"sun\" 0 4 0 0 -1 0 1 1 1 1\n",
    "bake 1 0000000000000000 0000000000000000 4096 16 1\n", "bake 1 0000000000000000 0000000000000000 17 16 1\n",
    "bake 1 0000000000000000 0000000000000000 16 16 60001\n", "bake 2 0000000000000000 0000000000000000 16 16 1\n",
    "bake 1 invalid-signatur 0000000000000000 16 16 1\n", "lmdata\n", "lmfill 1 abcdef\n", "chart 0 0 0 4 4\n",
    "bake 1 0000000000000000 0000000000000000 16 16 1\nchart 0 0 0 4 4\nlmfill 257 000000\n",
    "bake 1 0000000000000000 0000000000000000 16 16 1\nchart 0 0 0 4 4\nlmdata fffff\n",
    "bake 1 0000000000000000 0000000000000000 16 16 1\nchart 0 0 0 4 4\nlmdata zzzzzz\n",
    "bake 1 0000000000000000 0000000000000000 16 16 1\nchart 0 0 0 4 4\nlmfill 255 000000\n",
    "bake 1 0000000000000000 0000000000000000 16 16 1\nchart 0 15 0 4 4\nlmfill 256 000000\n",
    "bake 1 0000000000000000 0000000000000000 16 16 1\nchart 0 0 0 4 4\nchart 0 0 0 4 4\nlmfill 256 000000\n"
  };
  for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++) {
    char input[2048], name[128]; snprintf(input, sizeof input, "%s%send\n", base, bad[i]);
    snprintf(name, sizeof name, "malformed lighting record %u rejected transactionally", i + 1);
    CHECK(name, !parse(input, &l) && l.entity_count == old.entity_count && !strcmp(l.name, old.name) && !l.bake);
  }
  CHECK("PMAP3 cannot silently consume Sun", !parse("PANELKA_MAP 3\nspawn 1 \"s\" 0 0 0 0\nsun 2 \"sun\" 0 4 0 0 -1 0 1 1 1 1\nend\n", &l));
  CHECK("future PMAP5 remains rejected", !parse("PANELKA_MAP 5\nspawn 1 \"s\" 0 0 0 0\nend\n", &l));
  level_free(&old); level_free(&l);
}
static void demo(Level *l)
{
  setup(l); strcpy(l->name, "Lighting Lab - independent Sun test"); strcpy(l->objective, "SUN / OVERHANG / THIN WALL / RAMP / POINT LIGHT");
  memcpy(l->brushes[0].min, V3(-12, -.35f, -10), sizeof l->brushes[0].min);
  memcpy(l->brushes[0].max, V3(12, 0, 10), sizeof l->brushes[0].max);
  for (int k = 0; k < 6; k++) l->brushes[0].tex[k] = 34;
  box(l, "Central shadow block", V3(-1, 0, -1), V3(1, 3, 1), 5);
  box(l, "Overhang roof", V3(-8, 3, -3), V3(-3, 3.25f, 2), 5);
  box(l, "Overhang support", V3(-8, 0, -3), V3(-7.65f, 3, 2), 4);
  box(l, "Thin shadow wall - 8cm", V3(3, 0, -5), V3(3.08f, 3.5f, -.5f), 3);
  LevelBrush *ramp = box(l, "Lit ramp", V3(3, .01f, 2), V3(8, 2.4f, 5), 5); ramp->shape = LS_RAMP_XP;
  box(l, "Red lamp backdrop", V3(-9, 0, -5), V3(-3, 4, -4.75f), 3);
  LevelEntity *lamp = level_add_entity(l, LE_LIGHT); memcpy(lamp->pos, V3(-5, 1.6f, -3.9f), sizeof lamp->pos);
  memcpy(lamp->color, V3(.9f, .15f, .05f), sizeof lamp->color); lamp->radius = 7;
  LevelEntity *sun = sun_of(l); memcpy(sun->pos, V3(-5, 6, 5), sizeof sun->pos);
  memcpy(sun->direction, V3(.45f, -1, -.35f), sizeof sun->direction); norm3(sun->direction);
  memcpy(sun->color, V3(1, .92f, .76f), sizeof sun->color); sun->intensity = 1.05f;
  memcpy(l->ambient_color, V3(.65f, .76f, 1), sizeof l->ambient_color); l->ambient_intensity = .24f;
  l->entities[0].pos[0] = 7; l->entities[0].pos[2] = 8; l->entities[0].yaw = -.65f;
}
int main(int argc, char **argv)
{
  if (argc == 3 && !strcmp(argv[1], "--write-demo")) {
    FILE *exists = level_open_utf8(argv[2], false); if (exists) { fclose(exists); fprintf(stderr, "Refusing existing demo output\n"); return 2; }
    Level l; demo(&l); LevelError e; bool ok = bake(&l) && level_save(argv[2], &l, &e);
    printf("NEW LIGHTING DEMO: %s / %s\n", argv[2], ok ? lighting_state(&l) : "FAILED"); level_free(&l); return ok ? 0 : 1;
  }
  shadow_tests(); exact_geometry(); editor_and_limits(); malformed();
  world_build(); /* releases the last retained lightmap before sanitizer exit */
  printf("LIGHTING: %u passed, %u failed\n", passed, failed); return failed ? 1 : 0;
}
