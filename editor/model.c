/* Editor document operations, intentionally independent of Win32/OpenGL.
 * Tested on the host, including the exact operations used by mouse drags. */
#include "model.h"
#include "geometry.h"
#include "poly.h"
#include "lighting.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

struct EdSnapshot {
  Level level;
  uint32_t selected[ED_MAX_SELECTION];
  int selected_count;
  uint64_t revision;
};

static void snapshot_free(EdSnapshot *s)
{
  if (s) { level_free(&s->level); free(s); }
}
static void stack_clear(EdSnapshot **s, int *count)
{
  for (int i = 0; i < *count; i++) snapshot_free(s[i]);
  *count = 0;
}
static void stack_push(EdSnapshot **s, int *count, EdSnapshot *item)
{
  if (*count == ED_HISTORY) {
    snapshot_free(s[0]);
    memmove(s, s + 1, (ED_HISTORY - 1) * sizeof *s);
    (*count)--;
  }
  s[(*count)++] = item;
}
static EdSnapshot *snapshot_take(const EdDocument *d)
{
  EdSnapshot *s = calloc(1, sizeof *s);
  if (!s) return NULL;
  level_init(&s->level);
  if (!level_clone(&s->level, &d->level, false)) { snapshot_free(s); return NULL; }
  memcpy(s->selected, d->selected, (size_t)d->selected_count * sizeof d->selected[0]);
  s->selected_count = d->selected_count; s->revision = d->revision;
  return s;
}
static void snapshot_restore(EdDocument *d, EdSnapshot *s)
{
  /* Legacy details are immutable in this version, so undo never copies or
   * loses their potentially large buffer. Geometry/entities are independent. */
  LevelSurface *details = d->level.surfaces;
  int count = d->level.surface_count, cap = d->level.surface_capacity;
  d->level.surfaces = NULL;
  level_free(&d->level);
  d->level = s->level;
  level_init(&s->level);
  d->level.surfaces = details; d->level.surface_count = count; d->level.surface_capacity = cap;
  memcpy(d->selected, s->selected, (size_t)s->selected_count * sizeof s->selected[0]);
  d->selected_count = s->selected_count; d->revision = s->revision;
}

void ed_init(EdDocument *d)
{
  memset(d, 0, sizeof *d); level_init(&d->level);
  d->grid = 0.25f;
  d->snap = true;
  d->visible_groups = 15;
  d->revision = d->saved_revision = 1; d->next_revision = 2;
}
void ed_clear_history(EdDocument *d)
{
  stack_clear(d->undo, &d->undo_count); stack_clear(d->redo, &d->redo_count);
  snapshot_free(d->pending); d->pending = NULL;
}
void ed_free(EdDocument *d)
{
  ed_clear_history(d); level_free(&d->level);
}
void ed_mark_saved(EdDocument *d) { d->saved_revision = d->revision; }
bool ed_dirty(const EdDocument *d) { return d->revision != d->saved_revision; }
bool ed_load(EdDocument *d, const char *path, LevelError *e)
{
  if (!level_load(path, &d->level, e)) return false;
  ed_clear_history(d); d->selected_count = 0;
  d->revision = d->next_revision++; ed_mark_saved(d);
  return true;
}
bool ed_begin(EdDocument *d)
{
  if (d->pending) return false;
  d->pending = snapshot_take(d);
  return d->pending != NULL;
}
static bool same_editable(const Level *a, const Level *b)
{
  if (a->bake != b->bake || a->ambient_intensity != b->ambient_intensity || a->lightmap_scale != b->lightmap_scale ||
      memcmp(a->ambient_color, b->ambient_color, sizeof a->ambient_color)) return false;
  if (strcmp(a->name, b->name) || strcmp(a->objective, b->objective) || a->fog_density != b->fog_density ||
      a->kill_y != b->kill_y || a->legacy_objectives != b->legacy_objectives || a->next_id != b->next_id ||
      a->brush_count != b->brush_count || a->entity_count != b->entity_count ||
      a->texture_count != b->texture_count || a->displacement_count != b->displacement_count ||
      a->convex_count != b->convex_count || a->sky_yaw != b->sky_yaw || strcmp(a->sky, b->sky) ||
      memcmp(a->textures, b->textures, sizeof a->textures))
    return false;
  if (a->brush_count && memcmp(a->brushes, b->brushes, (size_t)a->brush_count * sizeof *a->brushes)) return false;
  if (a->entity_count && memcmp(a->entities, b->entities, (size_t)a->entity_count * sizeof *a->entities)) return false;
  if(a->displacement_count && memcmp(a->displacements,b->displacements,(size_t)a->displacement_count*sizeof *a->displacements))return false;
  if (a->convex_count && memcmp(a->convex, b->convex, (size_t)a->convex_count * sizeof *a->convex))
    return false;
  return true;
}
void ed_commit(EdDocument *d)
{
  if (!d->pending) return;
  if (same_editable(&d->pending->level, &d->level)) { snapshot_free(d->pending); d->pending = NULL; return; }
  stack_clear(d->redo, &d->redo_count);
  stack_push(d->undo, &d->undo_count, d->pending); d->pending = NULL;
  d->revision = d->next_revision++;
}
void ed_cancel(EdDocument *d)
{
  if (!d->pending) return;
  snapshot_restore(d, d->pending); snapshot_free(d->pending); d->pending = NULL;
}
static bool history(EdDocument *d, EdSnapshot **from, int *nfrom, EdSnapshot **to, int *nto)
{
  if (d->pending || !*nfrom) return false;
  EdSnapshot *current = snapshot_take(d);
  if (!current) return false;
  EdSnapshot *target = from[--(*nfrom)];
  snapshot_restore(d, target); snapshot_free(target);
  stack_push(to, nto, current);
  return true;
}
bool ed_undo(EdDocument *d) { return history(d, d->undo, &d->undo_count, d->redo, &d->redo_count); }
bool ed_redo(EdDocument *d) { return history(d, d->redo, &d->redo_count, d->undo, &d->undo_count); }

LevelBrush *ed_brush(EdDocument *d, uint32_t id)
{
  for (int i = 0; i < d->level.brush_count; i++) if (d->level.brushes[i].id == id) return &d->level.brushes[i];
  return NULL;
}
LevelEntity *ed_entity(EdDocument *d, uint32_t id)
{
  for (int i = 0; i < d->level.entity_count; i++) if (d->level.entities[i].id == id) return &d->level.entities[i];
  return NULL;
}
bool ed_selected(const EdDocument *d, uint32_t id)
{
  for (int i = 0; i < d->selected_count; i++) if (d->selected[i] == id) return true;
  return false;
}
void ed_clear_selection(EdDocument *d) { d->selected_count = 0; }
void ed_select(EdDocument *d, uint32_t id, bool toggle)
{
  if (!toggle) d->selected_count = 0;
  if (!id)
    return;
  for (int i = 0; i < d->selected_count; i++) if (d->selected[i] == id) {
    memmove(d->selected + i, d->selected + i + 1, (size_t)(--d->selected_count - i) * sizeof d->selected[0]);
    return;
  }
  if (ed_selectable(d, id) && d->selected_count < ED_MAX_SELECTION)
    d->selected[d->selected_count++] = id;
}
void ed_select_all(EdDocument *d)
{
  d->selected_count = 0;
  for (int i = 0; i < d->level.brush_count; i++)
    if (ed_selectable(d, d->level.brushes[i].id))
      d->selected[d->selected_count++] = d->level.brushes[i].id;
  for (int i = 0; i < d->level.entity_count; i++)
    if (ed_selectable(d, d->level.entities[i].id))
      d->selected[d->selected_count++] = d->level.entities[i].id;
}
static void include(float lo[3], float hi[3], const float a[3], const float b[3])
{
  for (int k = 0; k < 3; k++) { if (a[k] < lo[k]) lo[k] = a[k]; if (b[k] > hi[k]) hi[k] = b[k]; }
}
static bool bounds_level(const Level *l, const EdDocument *d, bool selected, float lo[3], float hi[3])
{
  bool any = false;
  for (int k = 0; k < 3; k++) { lo[k] = 1e9f; hi[k] = -1e9f; }
  for (int i = 0; i < l->brush_count; i++) {
    const LevelBrush *b = &l->brushes[i];
    if (selected && !ed_selected(d, b->id)) continue;
    if (!selected && !ed_visible(d, b->id))
      continue;
    include(lo, hi, b->min, b->max); any = true;
  }
  for (int i = 0; i < l->entity_count; i++) {
    const LevelEntity *e = &l->entities[i];
    if (selected && !ed_selected(d, e->id)) continue;
    if (!selected && !ed_visible(d, e->id))
      continue;
    float a[3], b[3]; for (int k = 0; k < 3; k++) { a[k] = e->pos[k] - 0.3f; b[k] = e->pos[k] + 0.3f; }
    include(lo, hi, a, b); any = true;
  }
  if (!selected) for (int i = 0; i < l->surface_count; i++) for (int j = 0; j < 4; j++) {
    include(lo, hi, l->surfaces[i].v[j].pos, l->surfaces[i].v[j].pos); any = true;
  }
  if (!any) for (int k = 0; k < 3; k++) { lo[k] = -4; hi[k] = 4; }
  return any;
}
bool ed_bounds(const EdDocument *d, bool selected, float lo[3], float hi[3])
{
  return bounds_level(&d->level, d, selected, lo, hi);
}
float ed_snap(const EdDocument *d, float v)
{
  return d->snap && d->grid > 0 ? roundf(v / d->grid) * d->grid : v;
}
void ed_translate(EdDocument *d, const float delta[3])
{
  if (!d->pending) return;
  const Level *old = &d->pending->level;
  for (int i = 0; i < old->brush_count; i++) {
    const LevelBrush *b = &old->brushes[i];
    if (!ed_selected(d, b->id)) continue;
    LevelBrush *o = ed_brush(d, b->id);
    if (o) for (int k = 0; k < 3; k++) { o->min[k] = b->min[k] + delta[k]; o->max[k] = b->max[k] + delta[k]; }
  }
  for (int i = 0; i < old->convex_count; i++) {
    const LevelConvex *p = &old->convex[i];
    if (!ed_selected(d, p->brush_id))
      continue;
    LevelConvex *o = level_convex(&d->level, p->brush_id);
    if (!o)
      continue;
    for (int j = 0; j < p->vertex_count; j++)
      for (int k = 0; k < 3; k++)
        o->vertex[j][k] = p->vertex[j][k] + delta[k];
  }
  for (int i = 0; i < old->entity_count; i++) {
    const LevelEntity *e = &old->entities[i];
    if (!ed_selected(d, e->id)) continue;
    LevelEntity *o = ed_entity(d, e->id);
    if (o) for (int k = 0; k < 3; k++) o->pos[k] = e->pos[k] + delta[k];
  }
}
void ed_resize(EdDocument *d, const float lo[3], const float hi[3])
{
  if (!d->pending) return;
  const Level *old = &d->pending->level;
  float a[3], b[3], scale[3];
  bounds_level(old, d, true, a, b);
  for (int k = 0; k < 3; k++) {
    if (!isfinite(lo[k]) || !isfinite(hi[k]) || hi[k] - lo[k] < 0.025f) return;
    scale[k] = (hi[k] - lo[k]) / fmaxf(0.025f, b[k] - a[k]);
  }
  for (int i = 0; i < old->brush_count; i++) {
    const LevelBrush *v = &old->brushes[i]; if (!ed_selected(d, v->id)) continue;
    LevelBrush *o = ed_brush(d, v->id);
    if (o) for (int k = 0; k < 3; k++) {
      o->min[k] = lo[k] + (v->min[k] - a[k]) * scale[k];
      o->max[k] = lo[k] + (v->max[k] - a[k]) * scale[k];
    }
  }
  for (int i = 0; i < old->convex_count; i++) {
    const LevelConvex *p = &old->convex[i];
    if (!ed_selected(d, p->brush_id))
      continue;
    LevelConvex *o = level_convex(&d->level, p->brush_id);
    if (!o)
      continue;
    for (int j = 0; j < p->vertex_count; j++)
      for (int k = 0; k < 3; k++)
        o->vertex[j][k] = lo[k] + (p->vertex[j][k] - a[k]) * scale[k];
  }
  for (int i = 0; i < old->entity_count; i++) {
    const LevelEntity *v = &old->entities[i]; if (!ed_selected(d, v->id)) continue;
    LevelEntity *o = ed_entity(d, v->id);
    if (o) for (int k = 0; k < 3; k++) o->pos[k] = lo[k] + (v->pos[k] - a[k]) * scale[k];
  }
}
bool ed_nudge(EdDocument *d, const float delta[3])
{
  if (!d->selected_count || !ed_begin(d)) return false;
  ed_translate(d, delta); ed_commit(d); return true;
}

bool ed_duplicate(EdDocument *d)
{
  if (!d->selected_count) return false;
  for (int i = 0; i < d->selected_count; i++) {
    LevelEntity *e = ed_entity(d, d->selected[i]);
    if (e && (e->type == LE_SPAWN || e->type == LE_GOAL || e->type == LE_SUN)) return false;
  }
  if (!ed_begin(d)) return false;
  int count = d->pending->selected_count; d->selected_count = 0;
  for (int i = 0; i < count; i++) {
    uint32_t id = d->pending->selected[i];
    LevelBrush *b = ed_brush(d, id);
    if (b) {
      LevelBrush copy = *b;
      LevelBrush *o = level_add_brush(&d->level); if (!o) goto bad;
      uint32_t next = o->id; *o = copy; o->id = next;
      o->min[0] += d->grid * 2; o->max[0] += d->grid * 2;
      o->min[2] += d->grid * 2; o->max[2] += d->grid * 2;
      d->selected[d->selected_count++] = next;
      const LevelConvex *poly = level_convex_const(&d->pending->level, id);
      if (poly) {
        LevelConvex *p = level_add_convex(&d->level, next);
        if (!p)
          goto bad;
        *p = *poly;
        p->brush_id = next;
        for (int j = 0; j < p->vertex_count; j++) {
          p->vertex[j][0] += d->grid * 2;
          p->vertex[j][2] += d->grid * 2;
        }
      }
      const LevelDisplacement *source=level_displacement_const(&d->pending->level,id);
      if(source) {
        LevelDisplacement *grid=level_add_displacement(&d->level,next,source->power);if(!grid)goto bad;
        *grid=*source;grid->brush_id=next;
      }
    } else {
      LevelEntity *e = ed_entity(d, id); if (!e) continue;
      int at = (int)(e - d->level.entities) + 1;
      LevelEntity copy = *e;
      if (copy.type == LE_CHECKPOINT) {
        int cp = 1;
        for (int j = 0; j < at; j++) if (d->level.entities[j].type == LE_CHECKPOINT) cp++;
        for (int j = 0; j < d->level.entity_count; j++)
          if (d->level.entities[j].type == LE_WAYPOINT && d->level.entities[j].leg >= cp) d->level.entities[j].leg++;
      }
      LevelEntity *o = level_add_entity(&d->level, copy.type); if (!o) goto bad;
      uint32_t next = o->id;
      memmove(d->level.entities + at + 1, d->level.entities + at,
              (size_t)(d->level.entity_count - at - 1) * sizeof *o);
      o = &d->level.entities[at]; *o = copy; o->id = next;
      o->pos[0] += d->grid * 2; o->pos[2] += d->grid * 2;
      d->selected[d->selected_count++] = next;
    }
  }
  ed_commit(d); return true;
bad:
  ed_cancel(d); return false;
}

bool ed_delete(EdDocument *d)
{
  if (!d->selected_count) return false;
  for (int i = 0; i < d->selected_count; i++) {
    LevelEntity *e = ed_entity(d, d->selected[i]); if (e && e->type == LE_SPAWN) return false;
  }
  if (!ed_begin(d)) return false;
  bool removed[LEVEL_MAX_CHECKPOINTS] = { false }; int cp = 1;
  for (int i = 0; i < d->level.entity_count; i++) if (d->level.entities[i].type == LE_CHECKPOINT) {
    if (cp < LEVEL_MAX_CHECKPOINTS) removed[cp] = ed_selected(d, d->level.entities[i].id);
    cp++;
  }
  int n = 0;
  for (int i = 0; i < d->level.brush_count; i++)
    if (!ed_selected(d, d->level.brushes[i].id)) d->level.brushes[n++] = d->level.brushes[i];
  d->level.brush_count = n; n = 0;
  for(int i=0;i<d->level.displacement_count;i++)
    if(!ed_selected(d,d->level.displacements[i].brush_id))d->level.displacements[n++]=d->level.displacements[i];
  d->level.displacement_count=n;n=0;
  for (int i = 0; i < d->level.convex_count; i++)
    if (!ed_selected(d, d->level.convex[i].brush_id))
      d->level.convex[n++] = d->level.convex[i];
  d->level.convex_count = n;
  n = 0;
  for (int i = 0; i < d->level.entity_count; i++) {
    LevelEntity e = d->level.entities[i];
    if (ed_selected(d, e.id)) continue;
    if (e.type == LE_WAYPOINT) {
      int old_leg = e.leg;
      for (int k = 1; k <= old_leg && k < LEVEL_MAX_CHECKPOINTS; k++) if (removed[k]) e.leg--;
    }
    d->level.entities[n++] = e;
  }
  d->level.entity_count = n; d->selected_count = 0;
  ed_commit(d); return true;
}

static LevelBrush *add_box(EdDocument *d, const float lo[3], const float hi[3], int material, const char *name)
{
  LevelBrush *b = level_add_brush(&d->level);
  if (!b) return NULL;
  memcpy(b->min, lo, sizeof b->min); memcpy(b->max, hi, sizeof b->max);
  for (int k = 0; k < 6; k++) b->tex[k] = (uint16_t)material;
  snprintf(b->name, sizeof b->name, "%s", name);
  d->selected[d->selected_count++] = b->id;
  return b;
}
bool ed_make_brush(EdDocument *d, const float lo[3], const float hi[3], int material)
{
  for (int k = 0; k < 3; k++) if (!isfinite(lo[k]) || !isfinite(hi[k]) || hi[k] - lo[k] < 0.025f) return false;
  if (!level_material_valid(material) || (material>=LEVEL_TEXTURE_FIRST && !level_texture(&d->level,material)) || !ed_begin(d)) return false;
  d->selected_count = 0;
  if (!add_box(d, lo, hi, material, "Block")) { ed_cancel(d); return false; }
  ed_commit(d); return true;
}
bool ed_make_entity(EdDocument *d, int type, const float p[3])
{
  int n = 0;
  for (int i = 0; i < d->level.entity_count; i++) if (d->level.entities[i].type == type) n++;
  static const int max[] = { 1, LEVEL_MAX_CHECKPOINTS - 1, LEVEL_MAX_PICKUPS, LEVEL_MAX_LIGHTS,
                            LEVEL_MAX_WAYPOINTS, LEVEL_MAX_OBSERVERS, 1, 1 };
  if (type < 0 || type >= LE_TYPE_COUNT || n >= max[type] || !ed_begin(d)) return false;
  LevelEntity *e = level_add_entity(&d->level, type);
  if (!e) { ed_cancel(d); return false; }
  memcpy(e->pos, p, sizeof e->pos);
  if (type == LE_WAYPOINT) {
    int leg = 0;
    for (int i = 0; i < d->level.entity_count - 1; i++)
      if (d->level.entities[i].type == LE_WAYPOINT) leg = d->level.entities[i].leg;
    e->leg = leg;
  }
  d->selected_count = 1; d->selected[0] = e->id;
  ed_commit(d); return true;
}
bool ed_make_room(EdDocument *d, const float a[3], const float b[3], float t, bool corridor)
{
  if (b[0] - a[0] < 2 || b[1] - a[1] < 2.5f || b[2] - a[2] < 2 || t < 0.05f || t > 2 || !ed_begin(d)) return false;
  d->selected_count = 0;
#define BOX(x0,y0,z0,x1,y1,z1,mat,name) do { \
  if (!add_box(d, (const float[3]){ x0,y0,z0 }, (const float[3]){ x1,y1,z1 }, mat, name)) goto bad; \
} while (0)
  BOX(a[0]-t,a[1]-t,a[2]-t,b[0]+t,a[1],b[2]+t,32,"Floor");
  BOX(a[0]-t,b[1],a[2]-t,b[0]+t,b[1]+t,b[2]+t,1,"Ceiling");
  BOX(a[0]-t,a[1],a[2]-t,a[0],b[1],b[2]+t,3,"Wall west");
  BOX(b[0],a[1],a[2]-t,b[0]+t,b[1],b[2]+t,3,"Wall east");
  if (!corridor) {
    BOX(a[0],a[1],a[2]-t,b[0],b[1],a[2],3,"Wall north");
    float middle = (a[0] + b[0]) * 0.5f, door = fminf(1.0f, (b[0]-a[0])*0.3f);
    BOX(a[0],a[1],b[2],middle-door,b[1],b[2]+t,3,"Door left");
    BOX(middle+door,a[1],b[2],b[0],b[1],b[2]+t,3,"Door right");
    if (b[1] - a[1] > 2.5f) BOX(middle-door,a[1]+2.5f,b[2],middle+door,b[1],b[2]+t,3,"Door lintel");
  }
#undef BOX
  ed_commit(d); return true;
bad:
  ed_cancel(d); return false;
}
bool ed_new_level(EdDocument *d)
{
  Level l; level_init(&l);
  LevelEntity *spawn = level_add_entity(&l, LE_SPAWN);
  if (!spawn) { level_free(&l); return false; }
  spawn->pos[2] = 4; strcpy(spawn->name, "Player start");
  LevelBrush *floor = level_add_brush(&l);
  if (!floor) { level_free(&l); return false; }
  memcpy(floor->min, (float[3]){ -6,-0.25f,-6 }, sizeof floor->min);
  memcpy(floor->max, (float[3]){ 6,0,6 }, sizeof floor->max);
  for (int k = 0; k < 6; k++) floor->tex[k] = 32;
  strcpy(floor->name, "Starter floor");
  ed_clear_history(d); level_free(&d->level); d->level = l;
  d->selected_count = 0; d->revision = d->next_revision++; d->saved_revision = 0;
  return true;
}

bool ed_sculpt_drag(EdDocument *d,uint32_t id,int x,int z,float delta,float radius)
{
  if(!d->pending || !isfinite(delta) || !isfinite(radius) || radius<0)return false;
  const Level *old=&d->pending->level;
  const LevelDisplacement *source=level_displacement_const(old,id);
  LevelDisplacement *target=level_displacement(&d->level,id);
  LevelBrush *b=ed_brush(d,id);const LevelBrush *original=NULL;
  for(int i=0;i<old->brush_count;i++)if(old->brushes[i].id==id)original=&old->brushes[i];
  if(!source || !target || !b || !original)return false;
  int m=1<<source->power;if(x<0 || x>m || z<0 || z>m)return false;
  float heights[LEVEL_DISP_VERTS]={0},top=original->min[1]+0.025f,base=original->min[1];
  for(int j=0;j<=m;j++)for(int i=0;i<=m;i++){
    float distance=hypotf((float)(i-x),(float)(j-z));
    float weight=radius>0?fmaxf(0,1-distance/radius):(i==x && j==z?1.0f:0.0f);
    weight=weight*weight*(3-2*weight);
    float h=base+source->height[j*LEVEL_DISP_STRIDE+i]*(original->max[1]-base)+delta*weight;
    h=fmaxf(base+0.025f,fminf(LEVEL_MAX_COORD,h));
    heights[j*LEVEL_DISP_STRIDE+i]=h;top=fmaxf(top,h);
  }
  b->max[1]=top;
  for(int j=0;j<=m;j++)for(int i=0;i<=m;i++)target->height[j*LEVEL_DISP_STRIDE+i]=(heights[j*LEVEL_DISP_STRIDE+i]-base)/(top-base);
  return true;
}

const Level *ed_drag_source(const EdDocument *d) { return d->pending ? &d->pending->level : NULL; }
unsigned ed_group(const EdDocument *d, uint32_t id) {
  for (int i = 0; i < d->level.brush_count; i++)
    if (d->level.brushes[i].id == id)
      return 1;
  for (int i = 0; i < d->level.entity_count; i++)
    if (d->level.entities[i].id == id) {
      int t = d->level.entities[i].type;
      return t == LE_LIGHT || t == LE_SUN ? 2 : t == LE_WAYPOINT || t == LE_OBSERVER ? 8 : 4;
    }
  return 0;
}
bool ed_visible(const EdDocument *d, uint32_t id) {
  if (!(ed_group(d, id) & d->visible_groups))
    return false;
  for (int i = 0; i < d->level.brush_count; i++)
    if (d->level.brushes[i].id == id)
      return !(d->level.brushes[i].editor_flags & EDITOR_HIDDEN);
  for (int i = 0; i < d->level.entity_count; i++)
    if (d->level.entities[i].id == id)
      return !(d->level.entities[i].editor_flags & EDITOR_HIDDEN);
  return false;
}
bool ed_selectable(const EdDocument *d, uint32_t id) {
  if (!ed_visible(d, id))
    return false;
  for (int i = 0; i < d->level.brush_count; i++)
    if (d->level.brushes[i].id == id)
      return !(d->level.brushes[i].editor_flags & EDITOR_LOCKED);
  for (int i = 0; i < d->level.entity_count; i++)
    if (d->level.entities[i].id == id)
      return !(d->level.entities[i].editor_flags & EDITOR_LOCKED);
  return false;
}
bool ed_flag_object(EdDocument *d, uint32_t id, unsigned flag) {
  if ((flag != EDITOR_HIDDEN && flag != EDITOR_LOCKED) || !ed_begin(d))
    return false;
  LevelBrush *b = ed_brush(d, id);
  LevelEntity *e = ed_entity(d, id);
  if (b)
    b->editor_flags ^= (uint8_t)flag;
  else if (e)
    e->editor_flags ^= (uint8_t)flag;
  else {
    ed_cancel(d);
    return false;
  }
  if (!ed_selectable(d, id) && ed_selected(d, id))
    ed_select(d, id, true);
  ed_commit(d);
  return true;
}
