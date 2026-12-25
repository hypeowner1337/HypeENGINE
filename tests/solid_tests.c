/* Portable acceptance for PMAP3 / convex tools / UV / editor-only visibility.
 * Built verbatim for native host, sanitizers and Windows. */
#include "geometry.h"
#include "model.h"
#include "poly.h"
#include "view.h"
#include "world.h"
#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <process.h>
#define PID _getpid
#else
#include <unistd.h>
#define PID getpid
#endif
static unsigned passed, failed;
static char file[160];
#define CHECK(label, expr)                                                                                   \
  do {                                                                                                       \
    if (expr) {                                                                                              \
      passed++;                                                                                              \
      printf("PASS: %s\n", label);                                                                           \
    } else {                                                                                                 \
      failed++;                                                                                              \
      fprintf(stderr, "FAIL: %s (line %d)\n", label, __LINE__);                                              \
    }                                                                                                        \
  } while (0)
static bool nearf(float a, float b) { return fabsf(a - b) < 0.003f; }
static float volume(const LevelConvex *p) {
  float sum = 0;
  for (int f = 0; f < p->face_count; f++) {
    const PolyFace *s = &p->face[f];
    for (int j = 1; j < s->count - 1; j++) {
      const float *a = p->vertex[s->index[0]], *b = p->vertex[s->index[j]], *c = p->vertex[s->index[j + 1]];
      sum += (a[0] * (b[1] * c[2] - b[2] * c[1]) + a[1] * (b[2] * c[0] - b[0] * c[2]) +
              a[2] * (b[0] * c[1] - b[1] * c[0])) /
             6;
    }
  }
  return sum;
}
static LevelBrush box(void) {
  LevelBrush b = {.id = 2, .solid = 1, .fine = 1, .min = {-3, 0, -2}, .max = {3, 4, 2}, .tint = {1, 1, 1}};
  for (int f = 0; f < 6; f++)
    b.tex[f] = 4;
  return b;
}
static bool uv_quad(const GeoQuad *q, void *ctx) {
  int *n = ctx;
  (*n)++;
  for (int j = 0; j < 4; j++)
    for (int k = 0; k < 2; k++)
      if (!isfinite(q->uv[j][k]) || q->uv[j][k] < -0.0001f || q->uv[j][k] > 1.0001f)
        return false;
  return true;
}
static void kernel(void) {
  LevelConvex *p = calloc(1, sizeof *p), *a = calloc(1, sizeof *a), *b = calloc(1, sizeof *b);
  if (!p || !a || !b)
    exit(2);
  LevelBrush brush = box();
  for (int shape = LS_BOX; shape <= LS_RAMP_ZN; shape++) {
    brush.shape = (uint8_t)shape;
    CHECK("box/ramp converts to outward closed convex", poly_from_brush(&brush, p));
    CHECK("converted solid preserves real volume", nearf(volume(p), shape == LS_BOX ? 96 : 48));
    CHECK("convex ray hits actual surface",
          geo_pick(&brush, NULL, p, V3(0, 10, 0), V3(0, -1, 0), &(float){0}, NULL));
  }
  brush.shape = LS_BOX;
  poly_from_brush(&brush, p);
  CHECK("oblique Clip closes both resulting solids",
        poly_clip(p, V3(1, 0.2f, 0.3f), 0, 32, a) && poly_clip(p, V3(-1, -0.2f, -0.3f), 0, 32, b));
  CHECK("Clip conserves volume without an overlapping AABB", nearf(volume(a) + volume(b), volume(p)));
  CHECK("empty clip is rejected", !poly_clip(p, V3(1, 0, 0), -10, 4, a));
  CHECK("zero normal is rejected", !poly_clip(p, V3(0, 0, 0), 0, 4, a));
  bool cylinders = true;
  for (int axis = 0; axis < 3; axis++)
    for (int sides = 3; sides <= 32; sides++)
      if (!poly_cylinder(p, V3(-2, 0, -2), V3(2, 4, 2), axis, sides, 32) || !poly_validate(p))
        cylinders = false;
  CHECK("Cylinder: 3..32 sides on all XYZ axes are real valid solids", cylinders);
  poly_cylinder(p, V3(-2, 0, -2), V3(2, 4, 2), 1, 16, 32);
  CHECK("cylinder corner of former AABB is empty",
        !poly_contains(p, V3(1.9f, 2, 1.9f)) && !poly_overlap(p, V3(1.9f, 1, 1.9f), 0.1f, 1.7f));
  CHECK("cylinder centre remains solid",
        poly_contains(p, V3(0, 2, 0)) && poly_overlap(p, V3(0, 1, 0), 0.3f, 1.7f));
  CHECK("cylinder footprint top is exact", nearf(poly_top_max(p, -0.3f, -0.3f, 0.3f, 0.3f, NULL), 4));
  CHECK("no phantom top outside cylinder", poly_top_max(p, 1.85f, 1.85f, 1.95f, 1.95f, NULL) == -FLT_MAX);
  bool bevels = true;
  for (int seg = 1; seg <= 4; seg++) {
    if (!poly_bevel(&brush, 0.4f, seg, p) || !poly_validate(p) || volume(p) >= 96)
      bevels = false;
  }
  CHECK("Bevel: chamfer and rounded all-edge segments produce closed geometry", bevels);
  CHECK("Bevel refuses a radius consuming the solid", !poly_bevel(&brush, 2, 3, p));
  poly_from_brush(&brush, p);
  p->vertex[7][0] += 1;
  CHECK("vertex hull rebuild supports custom convex architecture",
        poly_hull(p) && poly_validate(p) && p->vertex_count == 8);
  poly_from_brush(&brush, p);
  memcpy(p->vertex[7], V3(0, 2, 0), sizeof p->vertex[7]);
  CHECK("interior/concave vertex is rejected instead of silently disappearing", !poly_hull(p));
  poly_from_brush(&brush, p);
  p->face[0].index[0] = 191;
  CHECK("out-of-range face index is rejected", !poly_validate(p));
  free(p);
  free(a);
  free(b);
}
static void tools(void) {
  EdDocument d;
  ed_init(&d);
  ed_new_level(&d);
  LevelError error;
  CHECK("Cylinder model transaction", ed_make_cylinder(&d, V3(-2, 0, -2), V3(2, 4, 2), 1, 16, 4));
  uint32_t id = d.selected[0];
  int undo = d.undo_count;
  CHECK("cylinder engine mesh is not six box faces",
        level_validate(&d.level, &error) && world_build_level(&d.level));
  CHECK("in-game collision leaves cylinder AABB corners empty",
        !world_blocked(V3(1.9f, 1, 1.9f)) && world_blocked(V3(0, 1, 0)));
  float before = volume(level_convex(&d.level, id));
  CHECK("Rotate begins with real Undo snapshot", ed_begin(&d));
  CHECK("Rotate updates shared vertices on arbitrary axis",
        ed_rotate_drag(&d, 2, 30) && level_validate(&d.level, &error));
  CHECK("Rotate is snapshot-relative, not cumulative",
        ed_rotate_drag(&d, 2, 30) && nearf(volume(level_convex(&d.level, id)), before));
  ed_commit(&d);
  CHECK("one Rotate drag is one Undo",
        d.undo_count == undo + 1 && ed_undo(&d) && nearf(ed_brush(&d, id)->max[1], 4));
  CHECK("Rotate Redo restores actual slanted geometry",
        ed_redo(&d) && level_validate(&d.level, &error) && ed_brush(&d, id)->min[0] < -2.5f);
  ed_undo(&d);
  ed_select(&d, id, false);
  undo = d.undo_count;
  CHECK("Clip splits one brush into two selected convex solids",
        ed_clip_selection(&d, V3(1, 0, 0), 0, 2) && d.selected_count == 2 && d.level.convex_count == 2);
  CHECK("split volumes conserve cylinder volume",
        nearf(volume(level_convex(&d.level, d.selected[0])) + volume(level_convex(&d.level, d.selected[1])),
              before));
  CHECK("Clip has one atomic Undo and Redo", d.undo_count == undo + 1 && ed_undo(&d) &&
                                                 d.level.convex_count == 1 && ed_redo(&d) &&
                                                 d.level.convex_count == 2);
  ed_undo(&d);
  ed_select(&d, id, false);
  uint64_t rev = d.revision;
  CHECK("nonintersecting Clip leaves map/history unchanged", !ed_clip_selection(&d, V3(1, 0, 0), 100, 2) &&
                                                                 d.revision == rev && !d.pending &&
                                                                 d.level.convex_count == 1);
  CHECK("convex duplicate deep-copies all geometry",
        ed_duplicate(&d) && d.level.convex_count == 2 && level_validate(&d.level, &error));
  CHECK("convex delete removes owned geometry",
        ed_delete(&d) && d.level.convex_count == 1 && level_validate(&d.level, &error));
  ed_make_brush(&d, V3(5, 0, -2), V3(9, 4, 2), 4);
  uint32_t block = d.selected[0];
  bool selected[POLY_MAX_VERTS] = {0};
  selected[7] = true;
  ed_begin(&d);
  CHECK("Vertex Edit converts a box and moves a vertex",
        ed_vertex_drag(&d, block, selected, V3(1, 0, 0)) && level_validate(&d.level, &error));
  ed_commit(&d);
  CHECK("Vertex Edit Undo restores original primitive and ownership",
        ed_undo(&d) && ed_brush(&d, block)->shape == LS_BOX && !level_convex(&d.level, block));
  ed_begin(&d);
  CHECK("invalid vertex move does not change live brush",
        !ed_vertex_drag(&d, block, selected, V3(2, -2, 2)) && ed_brush(&d, block)->shape == LS_BOX);
  ed_cancel(&d);
  CHECK("Bevel is an atomic tool with actual shape",
        ed_bevel(&d, 0.3f, 3) && level_validate(&d.level, &error) && ed_brush(&d, block)->shape == LS_CONVEX);
  CHECK("Bevel Undo restores box", ed_undo(&d) && ed_brush(&d, block)->shape == LS_BOX);
  LevelUV uv = {.enabled = 1, .scale = {0.5f, 2}, .offset = {16, -32}, .rotation = 37};
  CHECK("Face Edit assigns only the chosen face and UV mapping", ed_face_apply(&d, block, 2, 50, &uv, 0) &&
                                                                     ed_brush(&d, block)->tex[2] == 50 &&
                                                                     ed_brush(&d, block)->tex[0] == 4);
  int count = 0;
  CHECK("rotated UVs split safely at atlas repeat boundaries",
        geo_surface_visit(ed_brush(&d, block), NULL, NULL, uv_quad, &count) && count > 6);
  CHECK("Fit maps one face into one tile",
        ed_face_apply(&d, block, 2, -1, NULL, 1) && nearf(ed_brush(&d, block)->uv[2].scale[0], 4.0f / 3));
  CHECK("Align to World restores shared metre-based planar mapping",
        ed_face_apply(&d, block, 2, -1, NULL, 2) && ed_brush(&d, block)->uv[2].scale[0] == 1 &&
            ed_brush(&d, block)->uv[2].offset[0] == 0);
  uv.scale[0] = 0;
  rev = d.revision;
  CHECK("zero texture scale is rejected atomically",
        !ed_face_apply(&d, block, 2, -1, &uv, 0) && d.revision == rev);
  CHECK("editor Lock is undoable and deselects the object",
        ed_flag_object(&d, block, EDITOR_LOCKED) && !ed_selectable(&d, block) && !ed_selected(&d, block));
  CHECK("editor Lock never changes runtime solid/hidden flags",
        ed_brush(&d, block)->solid == 1 && ed_brush(&d, block)->hidden == 0);
  ed_flag_object(&d, block, EDITOR_LOCKED);
  ed_select(&d, block, false);
  CHECK("editor eye hides object without game invisibility",
        ed_flag_object(&d, block, EDITOR_HIDDEN) && !ed_visible(&d, block) &&
            ed_brush(&d, block)->hidden == 0 && world_build_level(&d.level) && world_blocked(V3(7, 1, 0)));
  CHECK("PMAP3 roundtrip persists convex, UV and editor state", level_save(file, &d.level, &error));
  Level copy;
  level_init(&copy);
  CHECK("PMAP3 loads through shared parser", level_load(file, &copy, &error) &&
                                                 copy.convex_count == d.level.convex_count &&
                                                 copy.brush_count == d.level.brush_count);
  if (copy.brush_count) {
    bool same = true;
    for (int i = 0; i < copy.brush_count; i++)
      if (memcmp(&copy.brushes[i], &d.level.brushes[i], sizeof(LevelBrush)))
        same = false;
    CHECK("PMAP3 brush/UV/editor data is exact", same);
  }
  if (copy.convex_count)
    CHECK("PMAP3 polygon data roundtrips exactly",
          !memcmp(copy.convex, d.level.convex, (size_t)copy.convex_count * sizeof *copy.convex));
  level_free(&copy);
  ed_free(&d);
}
static void sculpt(void) {
  EdDocument d;
  ed_init(&d);
  ed_new_level(&d);
  ed_make_brush(&d, V3(-4, -1, -4), V3(4, 0, 4), 36);
  ed_make_displacement(&d, 3);
  uint32_t id = d.selected[0];
  int before = d.undo_count;
  ed_begin(&d);
  CHECK("radius brush raises several existing surface vertices",
        ed_sculpt_area(&d, 0, 0, 2.1f, 2, 0, 0, true));
  CHECK("radius stroke is relative to initial snapshot", ed_sculpt_area(&d, 0, 0, 2.1f, 2, 0, 0, true));
  LevelBrush *b = ed_brush(&d, id);
  LevelDisplacement *g = level_displacement(&d.level, id);
  CHECK("radius is in metres with smooth falloff and unaffected boundary",
        nearf(geo_top(b->min, b->max, b->shape, g, 0, 0, NULL), 2) &&
            geo_top(b->min, b->max, b->shape, g, 1, 0, NULL) > 0.5f &&
            nearf(geo_top(b->min, b->max, b->shape, g, 4, 4, NULL), 0));
  ed_commit(&d);
  CHECK("entire brush stroke is one Undo",
        d.undo_count == before + 1 && ed_undo(&d) && nearf(ed_brush(&d, id)->max[1], 0) && ed_redo(&d));
  ed_begin(&d);
  CHECK("brush Smooth operates on selected heightfield patch", ed_sculpt_area(&d, 0, 0, 2, 1, 1, 0, true));
  ed_commit(&d);
  ed_begin(&d);
  CHECK("brush Flatten approaches a visible target height", ed_sculpt_area(&d, 0, 0, 2, 1, 2, 0.5f, true));
  ed_commit(&d);
  b = ed_brush(&d, id);
  g = level_displacement(&d.level, id);
  CHECK("flattened centre has expected Y", nearf(geo_top(b->min, b->max, b->shape, g, 0, 0, NULL), 0.5f));
  CHECK("point editing and Subdivide still work after radius sculpt",
        ed_subdivide(&d) && ed_begin(&d) && ed_sculpt_drag(&d, id, 8, 8, 0.25f, 0));
  ed_commit(&d);
  ed_free(&d);
}
/* Regression coverage for rejected previews, malformed PMAP3 and live physics.
 */
static bool same_geometry(const Level *a, const Level *b) {
  return a->brush_count == b->brush_count && a->entity_count == b->entity_count &&
         a->convex_count == b->convex_count && a->displacement_count == b->displacement_count &&
         a->next_id == b->next_id &&
         !memcmp(a->brushes, b->brushes, (size_t)a->brush_count * sizeof *a->brushes) &&
         !memcmp(a->entities, b->entities, (size_t)a->entity_count * sizeof *a->entities) &&
         (!a->convex_count || !memcmp(a->convex, b->convex, (size_t)a->convex_count * sizeof *a->convex));
}
static void atomic_tools(void) {
  EdDocument d;
  ed_init(&d);
  ed_new_level(&d);
  ed_make_brush(&d, V3(-1, 0, -1), V3(1, 2, 1), 4);
  uint32_t first = d.selected[0];
  ed_make_brush(&d, V3(7998, 0, 7998), V3(8000, 2, 8000), 4);
  uint32_t last = d.selected[0];
  ed_select(&d, first, false);
  ed_select(&d, last, true);
  Level original, preview;
  level_init(&original);
  level_init(&preview);
  level_clone(&original, &d.level, false);
  int history = d.undo_count;
  uint64_t revision = d.revision;
  LevelSurface *detail = level_add_surface(&d.level);
  detail->direction = 6;
  detail->v[0].pos[0] = 123;
  ed_begin(&d);
  CHECK("multi-object Rotate has a valid initial preview", ed_rotate_drag(&d, 1, 1));
  level_clone(&preview, &d.level, false);
  CHECK("later-object Rotate rejection rolls back every preview change",
        !ed_rotate_drag(&d, 1, 45) && same_geometry(&d.level, &preview) && d.level.surfaces == detail &&
            detail->v[0].pos[0] == 123);
  CHECK("zero-angle preview restores primitive ownership, not a fake convex box",
        ed_rotate_drag(&d, 1, 0) && same_geometry(&d.level, &original));
  ed_commit(&d);
  CHECK("zero-net Rotate adds no Undo or dirty revision",
        d.undo_count == history && d.revision == revision && d.level.surfaces == detail);
  ed_begin(&d);
  ed_rotate_drag(&d, 1, 1);
  ed_cancel(&d);
  CHECK("Rotate cancel restores all solids and selections",
        same_geometry(&d.level, &original) && d.selected_count == 2);
  level_free(&original);
  level_free(&preview);
  ed_free(&d);

  ed_init(&d);
  ed_new_level(&d);
  ed_make_brush(&d, V3(-4, 0, -4), V3(4, 4, 4), 4);
  first = d.selected[0];
  ed_make_brush(&d, V3(10, 0, -4), V3(12, 0.2f, 4), 4);
  last = d.selected[0];
  ed_select(&d, first, false);
  ed_select(&d, last, true);
  level_init(&original);
  level_clone(&original, &d.level, false);
  history = d.undo_count;
  revision = d.revision;
  CHECK("later-object Bevel failure restores earlier converted box",
        !ed_bevel(&d, 0.25f, 3) && same_geometry(&d.level, &original) && !d.pending &&
            d.undo_count == history && d.revision == revision && d.selected_count == 2);
  CHECK("later-object Clip failure restores both source solids and ID allocator",
        !ed_clip_selection(&d, V3(1, 0, 0), 0, 2) && same_geometry(&d.level, &original) && !d.pending &&
            d.undo_count == history && d.selected_count == 2);
  CHECK("nonfinite Rotate inputs never change live geometry",
        ed_begin(&d) && !ed_rotate_drag(&d, 1, NAN) && same_geometry(&d.level, &original));
  ed_cancel(&d);
  CHECK("nonfinite Clip normal is rejected before history mutation",
        !ed_clip_selection(&d, V3(INFINITY, 0, 0), 0, 2) && same_geometry(&d.level, &original) && !d.pending);
  level_free(&original);
  ed_free(&d);
}
static char *serialise(const Level *l) {
  FILE *f = tmpfile();
  LevelError e;
  if (!f)
    return NULL;
  if (!level_write(f, l, &e) || fflush(f) || fseek(f, 0, SEEK_END)) {
    fclose(f);
    return NULL;
  }
  long size = ftell(f);
  if (size < 0 || fseek(f, 0, SEEK_SET)) {
    fclose(f);
    return NULL;
  }
  char *s = calloc((size_t)size + 1, 1);
  if (s && fread(s, 1, (size_t)size, f) != (size_t)size) {
    free(s);
    s = NULL;
  }
  fclose(f);
  return s;
}
static void reject_line(Level *sentinel, const char *base, const char *prefix, const char *replacement,
                        const char *label) {
  const char *a = strstr(base, prefix), *b = a ? strchr(a, '\n') : NULL;
  if (!a || !b) {
    CHECK(label, false);
    return;
  }
  b++;
  size_t head = (size_t)(a - base), length = head + strlen(replacement) + strlen(b) + 1;
  char *s = malloc(length);
  if (!s) {
    CHECK(label, false);
    return;
  }
  memcpy(s, base, head);
  strcpy(s + head, replacement);
  strcat(s, b);
  FILE *f = tmpfile();
  if (!f) {
    free(s);
    CHECK(label, false);
    return;
  }
  fputs(s, f);
  rewind(f);
  LevelBrush *brushes = sentinel->brushes;
  LevelConvex *convex = sentinel->convex;
  int count = sentinel->brush_count;
  LevelError e;
  bool ok = !level_read(f, sentinel, &e) && e.message[0] && sentinel->brushes == brushes &&
            sentinel->convex == convex && sentinel->brush_count == count;
  CHECK(label, ok);
  fclose(f);
  free(s);
}
static void malformed(void) {
  EdDocument d;
  ed_init(&d);
  ed_new_level(&d);
  ed_make_brush(&d, V3(-3, 0, -2), V3(3, 4, 2), 4);
  uint32_t id = d.selected[0];
  ed_begin(&d);
  ed_to_convex(&d, id);
  ed_commit(&d);
  char *base = serialise(&d.level);
  CHECK("PMAP3 malformed-test source serialises", base != NULL);
  if (!base) {
    ed_free(&d);
    return;
  }
  char point[64], face[64], buffer[512];
  snprintf(point, sizeof point, "polypoint %u 0 ", id);
  snprintf(face, sizeof face, "polyface %u 0 ", id);
#define BAD(prefix, replacement, label) reject_line(&d.level, base, prefix, replacement, label)
  snprintf(buffer, sizeof buffer, "polypoint %u 0 nan 0 0\n", id);
  BAD(point, buffer, "PMAP3 rejects NaN coordinates transactionally");
  snprintf(buffer, sizeof buffer, "polypoint %u 0 9000 0 0\n", id);
  BAD(point, buffer, "PMAP3 rejects out-of-world vertices transactionally");
  snprintf(buffer, sizeof buffer, "polypoint %u 1 -3 0 -2\n", id);
  BAD(point, buffer, "PMAP3 rejects skipped/duplicate point numbering");
  snprintf(buffer, sizeof buffer, "polypoint %u 192 -3 0 -2\n", id);
  BAD(point, buffer, "PMAP3 bounds point indices before array access");
  BAD(point, "", "PMAP3 rejects missing vertex records");
  snprintf(buffer, sizeof buffer, "polyface %u 128 4 3 0 1 2\n", id);
  BAD(face, buffer, "PMAP3 bounds face indices before array access");
  snprintf(buffer, sizeof buffer, "polyface %u 0 4 65 0 1 2\n", id);
  BAD(face, buffer, "PMAP3 rejects oversized polygon counts");
  snprintf(buffer, sizeof buffer, "polyface %u 0 4 3 0 1 192\n", id);
  BAD(face, buffer, "PMAP3 rejects polygon vertex index overflow");
  const PolyFace *s = &level_convex(&d.level, id)->face[0];
  snprintf(buffer, sizeof buffer, "polyface %u 0 4 4 %u %u %u %u\n", id, s->index[0], s->index[3],
           s->index[2], s->index[1]);
  BAD(face, buffer, "PMAP3 rejects inward polygon winding");
  snprintf(buffer, sizeof buffer, "polyface %u 0 4 4 %u %u %u %u\n", id, s->index[0], s->index[2],
           s->index[1], s->index[3]);
  BAD(face, buffer, "PMAP3 rejects self-crossing face outlines");
  BAD(face, "", "PMAP3 rejects open solids with a missing face");
  BAD("end", "convex 999\nend\n", "PMAP3 rejects orphan convex ownership");
  BAD("end", "convex 3\nend\n", "PMAP3 rejects duplicate convex ownership");
  BAD("end", "uv 3 0 0 1 0 0 0\nend\n", "PMAP3 rejects zero UV scale");
  BAD("end", "uv 3 0 1 1 100001 0 0\nend\n", "PMAP3 rejects unbounded UV offsets");
  BAD("end", "uv 3 0 1 1 0 0 inf\nend\n", "PMAP3 rejects nonfinite UV angles");
  BAD("end", "uv 3 127 1 1 0 0 0\nend\n", "PMAP3 rejects UVs on nonexistent faces");
  BAD("end", "uv 3 0 1 1 0 0 0\nuv 3 0 1 1 0 0 0\nend\n", "PMAP3 rejects duplicate UV records");
  BAD("end", "editor 3 4\nend\n", "PMAP3 rejects unknown editor flag bits");
  BAD("end", "editor 999 1\nend\n", "PMAP3 rejects orphan editor flags");
  BAD("end", "editor 3 1\neditor 3 2\nend\n", "PMAP3 rejects duplicate editor flag records");
  BAD("PANELKA_MAP 3", "PANELKA_MAP 2\n", "legacy PMAP2 cannot silently accept convex records");
  BAD("PANELKA_MAP 3", "PANELKA_MAP 5\n", "future PMAP versions are rejected, not guessed");
  LevelConvex *p = level_convex(&d.level, id);
  LevelError e;
  for (int i = 0; i < p->vertex_count; i++)
    p->vertex[i][0] += 0.25f;
  CHECK("PMAP3 validator rejects stale AABB even for a valid closed polyhedron",
        !level_validate(&d.level, &e) && strstr(e.message, "stale bounds"));
  free(base);
  ed_free(&d);
#undef BAD
}
typedef struct {
  int top;
  bool exact;
} UVProbe;
static bool check_stable_uv(const GeoQuad *q, void *ctx) {
  UVProbe *p = ctx;
  if (q->face != 2)
    return true;
  p->top++;
  for (int i = 0; i < 4; i++) {
    float expected_u = q->p[i][0] / 3, expected_v = -q->p[i][2] / 3;
    if (!nearf(q->uv[i][0] + q->repeat_u, expected_u) || !nearf(q->uv[i][1] + q->repeat_v, expected_v))
      p->exact = false;
  }
  return true;
}
static void mapping_and_contact(void) {
  EdDocument d;
  ed_init(&d);
  ed_new_level(&d);
  ed_make_brush(&d, V3(-4, -1, -4), V3(4, 0, 4), 36);
  uint32_t id = d.selected[0];
  ed_make_displacement(&d, 3);
  ed_begin(&d);
  ed_sculpt_area(&d, 0, 0, 3, 2, 0, 0, true);
  ed_commit(&d);
  LevelUV uv = {.scale = {1, 1}, .enabled = 1};
  ed_face_apply(&d, id, 2, -1, &uv, 0);
  UVProbe probe = {.exact = true};
  CHECK(
      "displaced top UVs share stable X/Z axes across all triangle normals",
      geo_surface_visit(ed_brush(&d, id), level_displacement(&d.level, id), NULL, check_stable_uv, &probe) &&
          probe.exact && probe.top > 64);
  CHECK("Fit on a sculpted face uses the entire stable planar footprint",
        ed_face_apply(&d, id, 2, -1, NULL, 1) && nearf(level_face_uv(&d.level, id, 2)->scale[0], 8.0f / 3) &&
            nearf(level_face_uv(&d.level, id, 2)->scale[1], 8.0f / 3));
  ed_free(&d);
  LevelConvex *p = malloc(sizeof *p), *out = malloc(sizeof *out);
  if (!p || !out)
    exit(2);
  bool bounds = true;
  for (int axis = 0; axis < 3; axis++)
    for (int sides = 3; sides <= 32; sides++) {
      float lo[3], hi[3];
      poly_cylinder(p, V3(-3, 0, -2), V3(3, 4, 2), axis, sides, 32);
      poly_bounds(p, lo, hi);
      for (int k = 0; k < 3; k++)
        if (!nearf(lo[k], ((float[]){-3, 0, -2})[k]) || !nearf(hi[k], ((float[]){3, 4, 2})[k]))
          bounds = false;
    }
  CHECK("all Cylinder side counts preserve requested real XYZ bounds", bounds);
  poly_cylinder(p, V3(-2, 0, -2), V3(2, 4, 2), 1, 16, 32);
  float n[3], depth;
  CHECK("convex crowbar probe returns the real oblique side normal",
        poly_contact(p, V3(1.5f, 1, 1.5f), 0.3f, 1.7f, n, &depth) && n[0] > .4f && n[2] > .4f &&
            fabsf(n[1]) < .01f && depth > 0);
  CHECK("convex contact probe does not invent an AABB-corner wall",
        !poly_contact(p, V3(1.9f, 1, 1.9f), 0.1f, 1.7f, n, NULL));
  CHECK("Clip rejects NaN planes without changing its source",
        !poly_clip(p, V3(NAN, 0, 0), 0, 4, out) && poly_validate(p));
  CHECK("Clip rejects infinite distances", !poly_clip(p, V3(1, 0, 0), INFINITY, 4, out));
  free(p);
  free(out);
}
static GamePlayerState player_state(void) {
  GamePlayerState p;
  game_player_state(&p);
  return p;
}
static void step_game(const GameInput *input, int count) {
  for (int i = 0; i < count; i++)
    game_step(input, 1.0f / 120);
}
static void convex_runtime(void) {
  EdDocument d;
  ed_init(&d);
  ed_new_level(&d);
  d.level.fog_density = .008f;
  d.level.brushes[0].min[0] = d.level.brushes[0].min[2] = -20;
  d.level.brushes[0].max[0] = d.level.brushes[0].max[2] = 20;
  ed_make_ramp(&d, V3(-6, 0, -6), V3(6, 3, 6), LS_RAMP_XP, 32);
  uint32_t id = d.selected[0];
  ed_begin(&d);
  ed_rotate_drag(&d, 1, 30);
  ed_commit(&d);
  LevelError e;
  char message[320];
  CHECK("PMAP3 rotated-ramp fixture loads through public game API",
        level_save(file, &d.level, &e) && game_init_map(file, message, sizeof message));
  const float c = .8660254038f, s = .5f;
  bool exact_top = true;
  for (int iz = 0; iz < 41; iz++)
    for (int ix = 0; ix < 41; ix++) {
      float x = -3.17f + 6.31f * ix / 40, z = -3.09f + 6.18f * iz / 40;
      if (!nearf(poly_top_max(level_convex(&d.level, id), x, z, x, z, NULL), 1.5f + .25f * (x * c - z * s)))
        exact_top = false;
    }
  CHECK("1681 point-floor probes on an oblique convex plane are stable", exact_top);
  GameInput forward = {.move_y = 1}, idle = {0};
  game_debug_set_pose(-7 * c, .02f, 7 * s, (float)M_PI / 3, 0);
  step_game(&idle, 40);
  int airborne = 0;
  float progress = 0;
  for (int i = 0; i < 520; i++) {
    step_game(&forward, 1);
    GamePlayerState p = player_state();
    progress = p.pos[0] * c - p.pos[2] * s;
    if (!p.grounded)
      airborne++;
    if (progress > 5.2f)
      break;
  }
  GamePlayerState top = player_state();
  CHECK("real player ascends a Y-rotated convex ramp continuously",
        progress > 5.1f && top.pos[1] > 2.7f && top.grounded && airborne < 8);
  game_debug_set_pose(top.pos[0], top.pos[1] + .01f, top.pos[2], (float)M_PI * 4 / 3, 0);
  step_game(&idle, 4);
  airborne = 0;
  for (int i = 0; i < 520; i++) {
    step_game(&forward, 1);
    GamePlayerState p = player_state();
    progress = p.pos[0] * c - p.pos[2] * s;
    if (!p.grounded)
      airborne++;
    if (progress < -5.4f)
      break;
  }
  printf("  convex descent: progress=%.6f y=%.6f grounded=%d airborne=%d "
         "pos=(%.4f,%.4f)\n",
         (double)progress, (double)player_state().pos[1], player_state().grounded, airborne,
         (double)player_state().pos[0], (double)player_state().pos[2]);
  CHECK("real player descends a convex incline without a ghost AABB",
        progress < -5.3f && player_state().pos[1] < .3f && player_state().grounded && airborne < 10);
  game_debug_set_pose(0, 6, 0, 0, 0);
  step_game(&idle, 220);
  float height = poly_top_max(level_convex(&d.level, id), -.3f, -.3f, .3f, .3f, NULL);
  CHECK("player landing matches the real convex footprint top",
        player_state().grounded && nearf(player_state().pos[1], height));
  float peak = height;
  GameInput jump = {.jump = true};
  step_game(&jump, 1);
  for (int i = 0; i < 220; i++) {
    step_game(&idle, 1);
    peak = fmaxf(peak, player_state().pos[1]);
  }
  CHECK("jump returns to the same slanted convex surface",
        peak > height + 1.5f && player_state().grounded && nearf(player_state().pos[1], height));
  game_debug_set_pose(7 * c, .02f, -7 * s, (float)M_PI * 4 / 3, 0);
  step_game(&idle, 40);
  step_game(&forward, 100);
  CHECK("convex ramp high side remains solid, not a climbable AABB",
        player_state().pos[0] * c - player_state().pos[2] * s > 6.25f && player_state().pos[1] < .1f);
  GameMesh before, after;
  game_world_mesh(&before);
  GamePlayerState was = player_state();
  LevelUV excessive = {.scale = {.03125f, .03125f}, .enabled = 1};
  ed_face_apply(&d, id, 0, -1, &excessive, 0);
  /* One deliberately dense but structurally legal top exceeds runtime output
   * budget. */
  d.level.brushes[0].uv[2] = excessive;
  d.level.brushes[0].fine = 4;
  CHECK("UV budget fixture is structurally valid", level_save(file, &d.level, &e));
  CHECK("runtime rejects pathological UV tessellation instead of truncating "
        "the mesh",
        !game_init_map(file, message, sizeof message));
  game_world_mesh(&after);
  CHECK("UV mesh-budget rollback keeps previous convex ownership and player "
        "state",
        before.vert_count == after.vert_count && nearf(player_state().pos[0], was.pos[0]) && box_count == 2 &&
            boxes[1].poly && poly_validate(boxes[1].poly));
  ed_free(&d);
  game_init();
}

int main(void) {
  snprintf(file, sizeof file, "panelka-solid-test-%lu.pmap", (unsigned long)PID());
  kernel();
  tools();
  sculpt();
  atomic_tools();
  malformed();
  mapping_and_contact();
  convex_runtime();
  remove(file);
  printf("SOLID TESTS: %u passed, %u failed\n", passed, failed);
  return failed ? 1 : 0;
}
