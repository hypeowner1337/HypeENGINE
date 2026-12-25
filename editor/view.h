#pragma once
#include "model.h"

enum EdViewType { ED_PERSPECTIVE, ED_TOP, ED_FRONT, ED_SIDE };
typedef struct {
  int type, x, y, width, height; /* content rectangle, excluding viewport header */
  float center[3], half_height; /* orthographic */
  float eye[3], yaw, pitch; /* perspective */
} EdView;
void ev_basis(const EdView *v, float right[3], float up[3], float forward[3]);
bool ev_project(const EdView *v, const float p[3], float *x, float *y, float *depth);
void ev_ray(const EdView *v, float x, float y, float origin[3], float direction[3]);
bool ev_plane(const EdView *v, float x, float y, const float point[3], const float normal[3], float out[3]);
bool ev_box_ray(const float origin[3], const float direction[3], const float lo[3], const float hi[3], float *distance);
uint32_t ev_pick(const EdView *v, const EdDocument *doc, float x, float y, bool show_colliders);
int ev_axis_hit(const EdView *v, const float center[3], float length, float x, float y);
void ev_frame(EdView *view, const float lo[3], const float hi[3]);
