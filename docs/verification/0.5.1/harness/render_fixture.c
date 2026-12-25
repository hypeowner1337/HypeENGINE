/* Reduced visual reproduction of the Box/Convex off-grid render seam.
 * Creates a NEW synthetic QA file only; never pass an existing authored map. */
#include "world.h"
#include <stdio.h>
#include <stdlib.h>

static LevelBrush *add(Level *l, const float lo[3], const float hi[3]) {
  LevelBrush *b = level_add_brush(l);
  if (!b) exit(2);
  memcpy(b->min, lo, sizeof b->min); memcpy(b->max, hi, sizeof b->max);
  for (int i = 0; i < 6; i++) b->tex[i] = 5;
  return b;
}
int main(int argc, char **argv) {
  if (argc != 2) return 2;
  FILE *existing = fopen(argv[1], "rb");
  if (existing) { fclose(existing); fputs("Refusing to overwrite existing file\n", stderr); return 2; }
  Level l; level_init(&l); strcpy(l.name, "0.5.1 synthetic Box-Convex seam QA");
  LevelEntity *e = level_add_entity(&l, LE_SPAWN);
  memcpy(e->pos, V3(6.4f, 0, 2.2f), sizeof e->pos);
  add(&l, V3(3, -.5f, -2), V3(10, 0, 5));
  LevelBrush *a = add(&l, V3(4.8f, 0, 0), V3(6.4f, 3, 1));
  LevelConvex *p = level_add_convex(&l, a->id);
  if (!p || !poly_from_brush(a, p)) return 2;
  p->brush_id = a->id; a->shape = LS_CONVEX;
  add(&l, V3(6.4f, 0, 0), V3(8, 3, 1));
  LevelError error;
  bool ok = level_save(argv[1], &l, &error);
  if (!ok) fprintf(stderr, "%s\n", error.message);
  level_free(&l); return ok ? 0 : 1;
}
