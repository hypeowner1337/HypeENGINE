/* Authoring data -> existing box/grid/light/mesh engine. No new renderer or
 * gameplay implementation. Legacy builders remain a safe, explicit fallback. */
#include "world.h"
#include "assets.h"
#include <stdio.h>
#include <stddef.h>
#include <stdlib.h>

float level_fog_density = 0.036f, level_kill_y = -10.0f;
int level_win_mode = LEVEL_WIN_TRAIN;
bool level_legacy_objectives = true;
char level_objective[LEVEL_TEXT_SIZE] = "ПОДНИМИСЬ ДО ЭЛЕКТРИЧКИ";
static Level active;
static bool have_active;

const char *level_runtime_name(void){return have_active?active.name:"PANELKA - The climb";}

void level_legacy_state(void)
{
  level_fog_density = 0.036f; level_kill_y = -10.0f;
  level_win_mode = LEVEL_WIN_TRAIN; level_legacy_objectives = true;
  strcpy(level_objective, "ПОДНИМИСЬ ДО ЭЛЕКТРИЧКИ");
}

void level_runtime_forget(void)
{
  if (have_active) level_free(&active);
  have_active = false;
}

void level_apply_world(const Level *l)
{
  cp_count = pickup_count = lamp_count = observer_count = route_count = 0;
  level_fog_density = l->fog_density; level_kill_y = l->kill_y;
  level_win_mode = LEVEL_WIN_NONE; level_legacy_objectives = l->legacy_objectives;
  memcpy(level_objective, l->objective, sizeof level_objective);
  memset(train_door, 0, sizeof(float) * 3);
  for (int i = 0; i < l->brush_count; i++) {
    const LevelBrush *b = &l->brushes[i];
    Box *o = bx(b->min[0], b->min[1], b->min[2], b->max[0], b->max[1], b->max[2], b->tex[0]);
    memcpy(o->tex, b->tex, sizeof o->tex);
    memcpy(o->tint, b->tint, sizeof o->tint);
    o->kind = b->kind; o->solid = b->solid != 0; o->hidden = b->hidden != 0;
    o->skip = b->skip; o->fine = b->fine; o->seed = b->seed;
    o->shape = b->shape;
    o->displacement = level_displacement_const(l, b->id);
    o->poly = level_convex_const(l, b->id);
    o->source = b;
  }
  /* Spawn is always checkpoint zero, regardless of its position in the file. */
  for (int i = 0; i < l->entity_count; i++) {
    const LevelEntity *e = &l->entities[i];
    if (e->type == LE_SPAWN) {
      memcpy(cps[0].pos, e->pos, sizeof e->pos); cps[0].yaw = e->yaw; cp_count = 1; break;
    }
  }
  for (int i = 0; i < l->entity_count; i++) {
    const LevelEntity *e = &l->entities[i];
    switch (e->type) {
    case LE_CHECKPOINT:
      memcpy(cps[cp_count].pos, e->pos, sizeof e->pos); cps[cp_count++].yaw = e->yaw; break;
    case LE_PICKUP:
      pickups[pickup_count] = (Pickup){ { e->pos[0], e->pos[1], e->pos[2] }, e->item,
                                       (float)pickup_count * 1.7f, false };
      pickup_count++; break;
    case LE_LIGHT:
      lamp(e->pos[0], e->pos[1], e->pos[2], e->color, e->radius, e->shaft, e->shaft_y);
      lamps[lamp_count - 1].flicker = (uint8_t)e->flicker; break;
    case LE_WAYPOINT:
      route[route_count] = (Waypoint){ { e->pos[0], e->pos[1], e->pos[2] }, e->leg, e->text };
      route_count++; break;
    case LE_OBSERVER: memcpy(observer_start[observer_count++], e->pos, sizeof e->pos); break;
    case LE_GOAL: memcpy(train_door, e->pos, sizeof e->pos); level_win_mode = e->mode; break;
    default: break;
    }
  }
}

bool level_runtime_load(const char *path, char *message, unsigned capacity)
{
  Level l; level_init(&l);
  LevelError error;
  if (!level_load(path, &l, &error)) {
    level_error_text(&error, message, capacity);
    level_free(&l); return false;
  }
  AssetSet *assets=NULL;
  if(!assets_prepare(&l,path,&assets,message,capacity)){level_free(&l);return false;}
  uint8_t was_broken[LEVEL_MAX_BRUSHES],was_near[LEVEL_MAX_PICKUPS];
  int old_boxes=box_count,old_pickups=pickup_count;float old_train=train_offset;
  for(int i=0;i<old_boxes;i++)was_broken[i]=(uint8_t)boxes[i].broken;
  for(int i=0;i<old_pickups;i++)was_near[i]=(uint8_t)pickups[i].near;
  if (!world_build_level(&l)) {
    /* Never leave a partially built world live. Loads occur before GPU upload,
     * not during a frame. Rebuild the last good world on a budget failure. */
    if (have_active) (void)world_build_level(&active);
    else world_build();
    if(box_count==old_boxes)for(int i=0;i<old_boxes;i++)boxes[i].broken=was_broken[i]!=0;
    if(pickup_count==old_pickups)for(int i=0;i<old_pickups;i++)pickups[i].near=was_near[i]!=0;
    train_offset=old_train;
    if (capacity) snprintf(message, capacity, "map exceeds mesh/range/train budget (60000 quads / 1200 ranges / 8000 moving vertices)");
    assets_discard(assets);level_free(&l); return false;
  }
  assets_commit(assets);
  level_runtime_forget(); active = l; have_active = true;
  const char *state = lighting_sun(&active) && lighting_current(&active) && !game_lightmap_pixels(NULL, NULL)
                        ? "MESH MISMATCH / REBAKE REQUIRED" : lighting_state(&active);
  if (capacity) snprintf(message, capacity, "%s: %d brushes, %d entities, %d detail quads; lighting: %s", active.name,
                         active.brush_count, active.entity_count, active.surface_count, state);
  return true;
}

bool level_capture_legacy(Level *l, const GameVertex *v, const uint8_t *dirs, unsigned quads)
{
  _Static_assert(offsetof(GameVertex, light_uv) == sizeof(LevelVertex), "legacy vertex prefix");
  strcpy(l->name, "PANELKA - The climb");
  strcpy(l->objective, "ПОДНИМИСЬ ДО ЭЛЕКТРИЧКИ");
  l->legacy_objectives = true;
  for (int i = 0; i < box_count; i++) {
    const Box *b = &boxes[i];
    LevelBrush *o = level_add_brush(l);
    if (!o) return false;
    snprintf(o->name, sizeof o->name, "%s %04d", b->kind == BK_TRAIN ? "Train" : b->kind == BK_BOARDS ? "Boards" :
             b->hidden ? "Collider" : b->solid ? "World" : "Detail", i + 1);
    memcpy(o->min, b->min, sizeof o->min); memcpy(o->max, b->max, sizeof o->max);
    memcpy(o->tex, b->tex, sizeof o->tex); memcpy(o->tint, b->tint, sizeof o->tint);
    o->kind = b->kind; o->solid = b->solid; o->hidden = b->hidden;
    o->skip = b->skip; o->fine = b->fine; o->seed = b->seed;
  }
  for (int i = 0; i < cp_count; i++) {
    LevelEntity *o = level_add_entity(l, i ? LE_CHECKPOINT : LE_SPAWN);
    if (!o) return false;
    memcpy(o->pos, cps[i].pos, sizeof o->pos); o->yaw = cps[i].yaw;
    snprintf(o->name, sizeof o->name, "%s %d", i ? "Checkpoint" : "Player start", i);
  }
  for (int i = 0; i < pickup_count; i++) {
    LevelEntity *o = level_add_entity(l, LE_PICKUP); if (!o) return false;
    memcpy(o->pos, pickups[i].pos, sizeof o->pos); o->item = pickups[i].item;
    snprintf(o->name, sizeof o->name, "Pickup %d", o->item);
  }
  for (int i = 0; i < lamp_count; i++) {
    LevelEntity *o = level_add_entity(l, LE_LIGHT); if (!o) return false;
    memcpy(o->pos, lamps[i].pos, sizeof o->pos); memcpy(o->color, lamps[i].color, sizeof o->color);
    o->radius = lamps[i].radius; o->shaft = lamps[i].shaft; o->flicker = lamps[i].flicker; o->shaft_y = lamps[i].shaft_y;
    snprintf(o->name, sizeof o->name, "Lamp %02d", i + 1);
  }
  for (int i = 0; i < route_count; i++) {
    LevelEntity *o = level_add_entity(l, LE_WAYPOINT); if (!o) return false;
    memcpy(o->pos, route[i].pos, sizeof o->pos); o->leg = route[i].leg;
    snprintf(o->text, sizeof o->text, "%s", route[i].hint);
    snprintf(o->name, sizeof o->name, "Route %02d - leg %d", i + 1, o->leg);
  }
  for (int i = 0; i < observer_count; i++) {
    LevelEntity *o = level_add_entity(l, LE_OBSERVER); if (!o) return false;
    memcpy(o->pos, observer_start[i], sizeof o->pos);
    snprintf(o->name, sizeof o->name, "Observer %d", i + 1);
  }
  LevelEntity *goal = level_add_entity(l, LE_GOAL);
  if (!goal) return false;
  memcpy(goal->pos, train_door, sizeof goal->pos); goal->mode = LEVEL_WIN_TRAIN;
  strcpy(goal->name, "Open train door");
  for (unsigned i = 0; i < quads; i++) {
    LevelSurface *s = level_add_surface(l); if (!s) return false;
    for (int j = 0; j < 4; j++) memcpy(&s->v[j], &v[i * 4 + (unsigned)j], sizeof s->v[j]);
    s->direction = dirs[i];
  }
  return true;
}
