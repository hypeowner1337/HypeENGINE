#pragma once
#include "level.h"

#define ED_MAX_SELECTION (LEVEL_MAX_BRUSHES + LEVEL_MAX_ENTITIES)
#define ED_HISTORY 48

typedef struct EdSnapshot EdSnapshot;
typedef struct {
  Level level;
  uint32_t selected[ED_MAX_SELECTION];
  int selected_count;
  float grid;
  bool snap;
  unsigned visible_groups; /* geometry, lights, gameplay, route/helpers */
  uint64_t revision, saved_revision, next_revision;
  EdSnapshot *undo[ED_HISTORY], *redo[ED_HISTORY], *pending;
  int undo_count, redo_count;
} EdDocument;

void ed_init(EdDocument *doc);
void ed_free(EdDocument *doc);
void ed_clear_history(EdDocument *doc);
void ed_mark_saved(EdDocument *doc);
bool ed_dirty(const EdDocument *doc);
bool ed_load(EdDocument *doc, const char *path, LevelError *error);
bool ed_begin(EdDocument *doc);
void ed_commit(EdDocument *doc);
void ed_cancel(EdDocument *doc);
bool ed_undo(EdDocument *doc);
bool ed_redo(EdDocument *doc);
LevelBrush *ed_brush(EdDocument *doc, uint32_t id);
LevelEntity *ed_entity(EdDocument *doc, uint32_t id);
bool ed_selected(const EdDocument *doc, uint32_t id);
void ed_select(EdDocument *doc, uint32_t id, bool toggle);
void ed_select_all(EdDocument *doc);
void ed_clear_selection(EdDocument *doc);
bool ed_bounds(const EdDocument *doc, bool selection_only, float lo[3], float hi[3]);
float ed_snap(const EdDocument *doc, float value);
/* Drag APIs derive every update from ed_begin's snapshot, not from the last
 * mouse event. A single drag is one undo step, including cancellation. */
void ed_translate(EdDocument *doc, const float delta[3]);
void ed_resize(EdDocument *doc, const float lo[3], const float hi[3]);
bool ed_nudge(EdDocument *doc, const float delta[3]);
bool ed_duplicate(EdDocument *doc);
bool ed_delete(EdDocument *doc);
bool ed_make_brush(EdDocument *doc, const float lo[3], const float hi[3], int material);
bool ed_set_shape(EdDocument *doc, int shape); /* box or one of four ramps */
bool ed_make_ramp(EdDocument *doc, const float lo[3], const float hi[3], int direction, int material);
/* Positive thickness hollows inward, negative thickness expands outward.
 * Selected box world brushes become six independent, non-overlapping walls. */
bool ed_make_hollow(EdDocument *doc, float thickness);
bool ed_make_displacement(EdDocument *doc, int power);
bool ed_subdivide(EdDocument *doc); /* smooth regular-quad refinement, max power 4 */
bool ed_smooth_displacement(EdDocument *doc);
/* Called repeatedly inside an ed_begin/commit drag. Delta is always relative
 * to the drag's snapshot. Radius is in grid cells; zero moves one vertex. */
bool ed_sculpt_drag(EdDocument *doc, uint32_t brush_id, int x, int z, float delta, float radius);
bool ed_make_entity(EdDocument *doc, int type, const float position[3]);
bool ed_make_room(EdDocument *doc, const float lo[3], const float hi[3], float thickness, bool corridor);
bool ed_new_level(EdDocument *doc);

const Level *ed_drag_source(const EdDocument *doc);
bool ed_to_convex(EdDocument *doc, uint32_t id);
bool ed_make_cylinder(EdDocument *doc, const float lo[3], const float hi[3], int axis, int sides,
                      int material);
bool ed_bevel(EdDocument *doc, float radius, int segments);
bool ed_rotate_drag(EdDocument *doc, int axis, float degrees);
bool ed_clip_selection(EdDocument *doc, const float normal[3], float distance, int keep);
bool ed_vertex_drag(EdDocument *doc, uint32_t id, const bool selected[POLY_MAX_VERTS], const float delta[3]);
bool ed_face_apply(EdDocument *doc, uint32_t id, int face, int material, const LevelUV *mapping,
                   int alignment);
bool ed_sculpt_area(EdDocument *doc, float x, float z, float radius, float amount, int mode, float flatten_y,
                    bool snapshot_relative);
bool ed_visible(const EdDocument *doc, uint32_t id);
bool ed_selectable(const EdDocument *doc, uint32_t id);
unsigned ed_group(const EdDocument *doc, uint32_t id);
bool ed_flag_object(EdDocument *doc, uint32_t id, unsigned flag);
