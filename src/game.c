// The rules: player physics, items, checkpoints, events, and what goes into a
// frame. The world itself is map.c on top of world.c.
#include "world.h"
#include "assets.h"

// Horror switches, off for now: thick fog spells, observers that hunt.
#define GAME_FOG_EVENTS 0
#define GAME_OBSERVER_HUNT 0

#define FOG_NORMAL 0.036f
#define FOG_THICK 0.42f
#define EYE 1.62f
#define RADIUS 0.3f
#define TALL 1.7f
#define STEP_UP 0.55f
#define BREAK_SPEED 7.0f

static struct {
  float pos[3], vel[3];
  float yaw, pitch;
  int item, prev_item;
  float pressure, pressure_delay;
  bool grounded, spraying, surface;
  float coyote, jump_buf, use_cd;
  bool flash;
  int checkpoint, way, deaths;
  bool won;
  float win_time, train_speed;
  float fog_density, fog_target, fog_timer;
  bool thick;
  float elapsed;
  float step_acc, air_time;
  float eye_lag, dip; // the camera eases over steps and sinks a little on landing
  float shock;        // tube flicker timer
  const char *msg;
  float msg_timer, msg_age;
  bool msg_red;
  uint32_t events;
} P;

static LevelCatalog map_catalog;
static bool menu_open, menu_loading;
static int menu_selected, menu_pending=-1;
static char map_directory[CATALOG_PATH];
static char menu_message[320], current_map[LEVEL_NAME_SIZE]="PANELKA - The climb", current_path[CATALOG_PATH];
static void respawn(bool caught);

int game_maps_scan(const char *directory)
{
  if(directory!=map_directory)snprintf(map_directory,sizeof map_directory,"%s",directory);
  (void)catalog_scan(&map_catalog,map_directory);
  menu_selected=0;
  for(int i=1;i<map_catalog.count;i++)if(!strcmp(map_catalog.maps[i].path,current_path))menu_selected=i;
  return map_catalog.count;
}
void game_menu_show(bool show){menu_open=show;if(!show)menu_message[0]=0;}
bool game_menu_open(void){return menu_open;}
const char *game_current_map(void){return current_map;}
const char *game_current_path(void){return current_path;}
bool game_map_request(char *path,uint32_t cap)
{
  if(menu_pending<0 || !cap)return false;
  const char *source=map_catalog.maps[menu_pending].path;
  if(strlen(source)>=cap)return false;
  strcpy(path,source);menu_pending=-1;return true;
}
void game_map_complete(bool success,const char *message)
{
  menu_loading=false;
  if(success){menu_open=false;menu_message[0]=0;}
  else {menu_open=true;snprintf(menu_message,sizeof menu_message,"%s",message?message:"Map load failed");}
}
static bool menu_step(const GameInput *in)
{
  if(in->menu_pressed){menu_open=!menu_open;menu_message[0]=0;return true;}
  if(!menu_open)return false;
  if(in->menu_cancel){menu_open=false;return true;}
  if(!menu_loading && in->menu_refresh && map_directory[0])game_maps_scan(map_directory);
  if(!menu_loading && map_catalog.count){
    if(in->menu_down)menu_selected=(menu_selected+1)%map_catalog.count;
    if(in->menu_up)menu_selected=(menu_selected+map_catalog.count-1)%map_catalog.count;
    if(in->menu_accept){menu_pending=menu_selected;menu_loading=true;}
    else if(in->restart_pressed){if(P.won)game_reset_run();else respawn(false);menu_open=false;}
  }
  return true;
}

static HandState hand;
static Observer observers[8];

static void set_msg(const char *text, float dur, bool red)
{
  P.msg = text;
  P.msg_timer = dur;
  P.msg_age = 0.0f;
  P.msg_red = red;
}

static int first_waypoint(int leg)
{
  int i = 0;
  while (i + 1 < route_count && route[i].leg < leg)
    i++;
  return i;
}

static void place_at_checkpoint(void)
{
  const Checkpoint *cp = &cps[P.checkpoint];
  P.pos[0] = cp->pos[0];
  P.pos[1] = cp->pos[1] + 0.02f;
  P.pos[2] = cp->pos[2];
  P.vel[0] = P.vel[1] = P.vel[2] = 0.0f;
  P.yaw = cp->yaw;
  P.pitch = 0.0f;
  P.grounded = false;
  P.air_time = P.eye_lag = P.dip = 0.0f;
  P.way = first_waypoint(P.checkpoint);
}

static void respawn(bool caught)
{
  place_at_checkpoint();
  P.deaths++;
  P.events |= EV_RESPAWN;
  if (caught) {
    P.events |= EV_CAUGHT;
    set_msg("ОНО БЫЛО РЯДОМ", 2.2f, true);
  } else {
    set_msg("СНОВА НА КОНТРОЛЕ", 1.6f, false);
  }
}

static bool touches(const Box *b, const float p[3])
{
  return box_touches(b,p,RADIUS,TALL);
}

#define NEAR_MAX 256
static uint16_t near_id[NEAR_MAX];

static int near_player(float pad, uint16_t *ids)
{
  return world_near(V3(P.pos[0] - RADIUS - pad, P.pos[1] - pad, P.pos[2] - RADIUS - pad),
                    V3(P.pos[0] + RADIUS + pad, P.pos[1] + TALL + pad, P.pos[2] + RADIUS + pad), ids, NEAR_MAX);
}

static bool try_step(const Box *b, float top)
{
  if (top - P.pos[1] > STEP_UP || top <= P.pos[1])
    return false;
  static uint16_t ids[NEAR_MAX];
  float up[3] = { P.pos[0], top, P.pos[2] };
  int n = near_player(STEP_UP, ids);
  for (int i = 0; i < n; i++)
    if (&boxes[ids[i]] != b && touches(&boxes[ids[i]], up))
      return false;
  P.eye_lag = clampf(P.eye_lag - (top - P.pos[1]), -0.7f, 0.0f);
  P.pos[1] = top;
  return true;
}

static void break_boards(void)
{
  for (int i = 0; i < box_count; i++)
    if (boxes[i].kind == BK_BOARDS)
      boxes[i].broken = true;
  float c[3];
  world_boards_debris(c);
  fx_splinters(c, P.vel);
  P.events |= EV_BREAK;
  P.dip = 0.12f;
  P.vel[0] *= 0.7f; // the blow is felt, and the splinters fly on ahead
  P.vel[2] *= 0.7f;
  set_msg("ДОСКИ РАЗБИТЫ", 2.0f, false);
}

static void move_axis(int axis, float delta)
{
  if (delta == 0.0f)
    return;
  float previous_axis = P.pos[axis];
  P.pos[axis] += delta;
  int n = near_player(0.0f, near_id);
  for (int i = 0; i < n; i++) {
    Box *b = &boxes[near_id[i]];
    if (b->broken || !touches(b, P.pos))
      continue;
    if (b->kind == BK_BOARDS && hypotf(P.vel[0], P.vel[2]) > BREAK_SPEED) {
      break_boards();
      continue;
    }
    float lo[3], hi[3];
    box_bounds(b, lo, hi);
    float normal[3],top=box_top(b,P.pos,RADIUS,normal);
    if (axis != 1) {
      if ((b->shape==LS_BOX || normal[1]>=0.60f) && try_step(b, top))
        continue;
      if (b->poly) {
        float a = previous_axis, z = P.pos[axis];
        for (int j = 0; j < 16; j++) {
          P.pos[axis] = (a + z) * 0.5f;
          if (touches(b, P.pos))
            z = P.pos[axis];
          else
            a = P.pos[axis];
        }
        P.pos[axis] = a;
      } else {
        float stop = delta > 0 ? lo[axis] - RADIUS - 0.001f : hi[axis] + RADIUS + 0.001f;
        /* AABB correction may only shorten this attempted step. If the body
         * was already slightly embedded (e.g. at a support seam), snapping to
         * a remote edge of a large floor is not a valid depenetration. */
        float attempted = P.pos[axis];
        P.pos[axis] = stop >= fminf(previous_axis, attempted) && stop <= fmaxf(previous_axis, attempted)
                          ? stop : previous_axis;
      }
      P.vel[axis] *= 0.2f;
    } else if (delta < 0) {
      float hit = -P.vel[1];
      if (hit > 9.0f)
        P.events |= EV_LAND;
      else if (hit > 2.5f)
        P.events |= EV_STEP;
      if (hit > 4.0f) {
        fx_land(P.pos, clampf((hit - 4.0f) / 14.0f, 0.0f, 1.0f));
        P.dip = clampf((hit - 3.0f) * 0.018f, 0.0f, 0.26f);
      }
      P.pos[1] = top;
      P.vel[1] = 0.0f;
      P.grounded = true;
    } else {
      if (b->poly) {
        float a = previous_axis, z = P.pos[1];
        for (int j = 0; j < 16; j++) {
          P.pos[1] = (a + z) * 0.5f;
          if (touches(b, P.pos))
            z = P.pos[1];
          else
            a = P.pos[1];
        }
        P.pos[1] = a;
      } else
        P.pos[1] = lo[1] - TALL - 0.001f;
      P.vel[1] = 0.0f;
    }
  }
}

// Is there solid geometry within `pad` of the player? Gives the contact normal,
// pointing from the surface to the player. The crowbar only launches off
// something: swinging in open air does nothing.
static bool probe_surface(float n[3], float pad)
{
  float lo[3] = { P.pos[0] - RADIUS - pad, P.pos[1] - pad, P.pos[2] - RADIUS - pad };
  float hi[3] = { P.pos[0] + RADIUS + pad, P.pos[1] + TALL + pad, P.pos[2] + RADIUS + pad };
  float best = 1e30f, poly_normal[3] = {0};
  int axis = -1, sign = 0, count = near_player(pad, near_id);
  for (int i = 0; i < count; i++) {
    float blo[3], bhi[3];
    const Box *b=&boxes[near_id[i]];
    if(!box_touches(b,V3(P.pos[0],P.pos[1]-pad,P.pos[2]),RADIUS+pad,TALL+pad*2))continue;
    if (b->poly) {
      float nn[3], depth;
      if (poly_contact(b->poly, V3(P.pos[0], P.pos[1] - pad, P.pos[2]), RADIUS + pad, TALL + pad * 2, nn,
                       &depth) &&
          depth < best) {
        best = depth;
        axis = 3;
        memcpy(poly_normal, nn, sizeof nn);
      }
      continue;
    }
    box_bounds(b, blo, bhi);
    bhi[1]=box_top(b,P.pos,RADIUS+pad,NULL);
    for (int k = 0; k < 3; k++) {
      if (hi[k] - blo[k] < best)
        best = hi[k] - blo[k], axis = k, sign = -1;
      if (bhi[k] - lo[k] < best)
        best = bhi[k] - lo[k], axis = k, sign = 1;
    }
  }
  n[0] = n[1] = n[2] = 0.0f;
  if (axis < 0)
    return false;
  if (axis == 3) {
    memcpy(n, poly_normal, sizeof poly_normal);
    return true;
  }
  n[axis] = (float)sign;
  if(axis==1 && sign>0) {
    float best_top=-1e30f;
    for(int i=0;i<count;i++) {
      const Box *b=&boxes[near_id[i]];
      float nn[3],top=box_top(b,P.pos,RADIUS+pad,nn);
      if(b->shape!=LS_BOX && top>=P.pos[1]-pad && top<=P.pos[1]+pad && top>best_top &&
         box_touches(b,V3(P.pos[0],P.pos[1]-pad,P.pos[2]),RADIUS+pad,TALL+pad*2)) {best_top=top;memcpy(n,nn,sizeof nn);}
    }
  }
  return true;
}

static void make_view(View *v)
{
  float cp = cosf(P.pitch);
  v->yaw = P.yaw;
  v->pitch = P.pitch;
  v->eye[0] = P.pos[0];
  v->eye[1] = P.pos[1] + EYE + P.eye_lag - P.dip;
  v->eye[2] = P.pos[2];
  v->fwd[0] = sinf(P.yaw) * cp;
  v->fwd[1] = sinf(P.pitch);
  v->fwd[2] = -cosf(P.yaw) * cp;
  v->right[0] = cosf(P.yaw);
  v->right[1] = 0.0f;
  v->right[2] = sinf(P.yaw);
  cross3(v->right, v->fwd, v->up);
}

void game_reset_run(void)
{
  for (int i = 0; i < box_count; i++)
    boxes[i].broken = false;
  train_offset = 0.0f;
  memset(&P, 0, sizeof P);
  memset(&hand, 0, sizeof hand);
  for (int i = 0; i < observer_count; i++) {
    memcpy(observers[i].pos, observer_start[i], sizeof observers[i].pos);
    observers[i].timer = 2.0f;
    observers[i].stare = 0.0f;
  }
  for (int i = 0; i < pickup_count; i++)
    pickups[i].near = false;
  P.pressure = 100.0f;
  P.fog_density = P.fog_target = level_fog_density;
  P.fog_timer = 24.0f;
  place_at_checkpoint();
  fx_reset();
}

void game_init(void)
{
  level_runtime_forget();
  assets_reset();
  world_build();
  game_reset_run();
  strcpy(current_map,"PANELKA - The climb");current_path[0]=0;
  set_msg("ПОДНИМИСЬ ДО ЭЛЕКТРИЧКИ", 4.0f, false);
}

bool game_init_map(const char *path, char *message, uint32_t capacity)
{
  if(strlen(path)>=sizeof current_path) {if(capacity)snprintf(message,capacity,"map path too long");return false;}
  if (!level_runtime_load(path, message, capacity)) return false;
  snprintf(current_map,sizeof current_map,"%s",level_runtime_name());strcpy(current_path,path);
  game_reset_run();
  set_msg(level_objective, 4.0f, false);
  return true;
}

static void pickup_item(int item, const float at[3])
{
  P.prev_item = P.item;
  P.item = item;
  P.events |= EV_PICKUP;
  hand.raise = 1.0f;
  hand.use = 0.0f;
  fx_pickup(at);
  if (item == ITEM_CROWBAR)
    set_msg("ЛОМ: БЕЙ СТЕНУ ИЛИ ПОЛ — РЫВОК", 2.8f, false);
  else if (item == ITEM_EXTINGUISHER)
    set_msg("ОГНЕТУШИТЕЛЬ: ДЕРЖИ X — ЛЕТИ", 2.8f, false);
  else if (item == ITEM_CART)
    set_msg("ТЕЛЕЖКА: РАЗГОНИСЬ И ТАРАНЬ ДОСКИ", 2.8f, false);
}

// Where along the look the crowbar meets something: for sparks and dust.
static void strike_point(const View *v, const float n[3], float out[3])
{
  for (float d = 0.4f; d < 2.0f; d += 0.06f) {
    for (int k = 0; k < 3; k++)
      out[k] = v->eye[k] + v->fwd[k] * d;
    if (world_blocked(out)) {
      for (int k = 0; k < 3; k++)
        out[k] = v->eye[k] + v->fwd[k] * (d - 0.08f);
      return;
    }
  }
  if (n[1] > 0.5f) { // the floor is under the picture: show it at the claw
    for (int k = 0; k < 3; k++)
      out[k] = v->eye[k] + v->fwd[k] * 0.95f - v->right[k] * 0.22f - v->up[k] * 0.20f;
    out[1] = fmaxf(out[1], P.pos[1] + 0.05f);
  } else {
    for (int k = 0; k < 3; k++)
      out[k] = v->eye[k] - n[k] * (k == 1 ? 0.3f : 0.4f) + (k == 1 ? -0.25f : 0.0f);
  }
}

static void strike(const View *v)
{
  float n[3], lx = sinf(P.yaw), lz = -cosf(P.yaw), at[3];
  if (!probe_surface(n, 0.24f))
    return;
  if (n[1] > 0.7f) { // floor: hop up and toward the look
    P.vel[0] = lx * 4.0f;
    P.vel[2] = lz * 4.0f;
    P.vel[1] = 9.5f;
  } else if (n[1] < -0.7f) { // ceiling: shove off downward
    P.vel[0] = lx * 7.0f;
    P.vel[2] = lz * 7.0f;
    P.vel[1] = -5.0f;
  } else { // wall: bounce away and up, steered by aim
    P.vel[0] = n[0] * 10.0f + lx * 2.5f;
    P.vel[2] = n[2] * 10.0f + lz * 2.5f;
    P.vel[1] = 6.0f + (P.vel[1] > 0.0f ? P.vel[1] * 0.25f : 0.0f);
  }
  strike_point(v, n, at);
  fx_strike(at, n, v->eye, P.vel);
  if (n[1] > 0.7f)
    fx_land(P.pos, 0.4f);
  hand.strike = 1.0f;
  P.grounded = false;
  P.use_cd = 0.55f;
  P.events |= EV_ITEM_USE | EV_STRIKE;
}

// The route: which waypoint the marker shows. Reaching any later one of the
// same leg counts as passing those before it.
static void follow_route(void)
{
  if (!route_count) return;
  for (int i = route_count - 1; i >= P.way; i--) {
    const Waypoint *w = &route[i];
    float dy = P.pos[1] - w->pos[1];
    if (w->leg != P.checkpoint || hypotf(P.pos[0] - w->pos[0], P.pos[2] - w->pos[2]) > 2.6f || dy < -1.2f || dy > 3.5f)
      continue;
    if (i + 1 < route_count)
      P.way = i + 1;
    break;
  }
  if (route[P.way].leg < P.checkpoint)
    P.way = first_waypoint(P.checkpoint);
}

static bool step_observers(const View *v, float dt)
{
  // They creep only while unobserved; staring too long, or touching one, sends
  // the player back.
  for (int i = 0; i < observer_count; i++) {
    Observer *o = &observers[i];
    float d[3] = { o->pos[0] - v->eye[0], o->pos[1] + 1.0f - v->eye[1], o->pos[2] - v->eye[2] };
    float dist = norm3(d);
    bool seen = dist < 24.0f && dot3(d, v->fwd) > 0.78f;
    if (dist < 1.35f)
      return true;
    o->stare = seen && dist < 9.0f ? o->stare + dt : fmaxf(o->stare - dt, 0.0f);
    if (o->stare > 2.4f)
      return true;
    if (seen || (o->timer -= dt) > 0.0f || dist < 1.6f)
      continue;
    float hx = P.pos[0] - o->pos[0], hz = P.pos[2] - o->pos[2], hl = hypotf(hx, hz);
    if (hl > 0.001f) {
      o->pos[0] += hx / hl * 0.85f;
      o->pos[2] += hz / hl * 0.85f;
    }
    o->timer = 2.1f + (float)(hash2(i, (int)P.elapsed, 3) % 15) * 0.1f;
  }
  return false;
}

static void step_win(float dt)
{
  if (level_win_mode != LEVEL_WIN_TRAIN) return;
  // Step aboard, turn to the platform, and off it goes.
  float t = P.elapsed - P.win_time, k = clampf(dt * 2.6f, 0.0f, 1.0f);
  if (t > 1.6f) {
    P.train_speed = fminf(P.train_speed + 3.5f * dt, 20.0f);
    if (train_offset < 900.0f)
      train_offset += P.train_speed * dt;
  }
  float turn = (float)M_PI - P.yaw;
  turn -= floorf(turn / (2.0f * (float)M_PI) + 0.5f) * 2.0f * (float)M_PI;
  if (t < 2.5f) {
    P.yaw += turn * k;
    P.pitch += -P.pitch * k;
  }
  P.pos[0] += (train_door[0] + train_offset - P.pos[0]) * (t > 1.6f ? 1.0f : k);
  P.pos[1] += (train_door[1] - P.pos[1]) * k;
  P.pos[2] += (train_door[2] - 2.2f - P.pos[2]) * k;
  P.vel[0] = P.vel[1] = P.vel[2] = 0.0f;
  P.grounded = true;
}

void game_step(const GameInput *in, float dt)
{
  if (in->debug_pressed) game_debug_show(!game_debug_visible());
  if(menu_step(in))return;
  dt = dt > 0.05f ? 0.05f : (dt <= 0.0f ? 0.016f : dt);
  P.elapsed += dt;
  P.msg_age += dt;
  if (P.msg_timer > 0.0f)
    P.msg_timer -= dt;
  P.use_cd -= dt;
  hand.time = P.elapsed;
  hand.use = fmaxf(hand.use - dt * 2.0f, 0.0f);
  hand.strike = fmaxf(hand.strike - dt * 5.0f, 0.0f);
  hand.raise = fmaxf(hand.raise - dt * 3.2f, 0.0f);
  P.eye_lag *= clampf(1.0f - dt * 13.0f, 0.0f, 1.0f);
  P.dip *= clampf(1.0f - dt * 9.0f, 0.0f, 1.0f);

  float free_look = P.won ? 0.4f : 1.0f;
  P.yaw += in->look_dx * free_look;
  P.pitch = clampf(P.pitch + in->look_dy * free_look, -1.45f, 1.45f);

  if (in->flash_pressed) {
    P.flash = !P.flash;
    P.events |= EV_ITEM_USE;
  }
  if (in->swap_pressed && P.prev_item != ITEM_NONE && P.prev_item != P.item && !P.won) {
    int tmp = P.item;
    P.item = P.prev_item;
    P.prev_item = tmp;
    hand.raise = 1.0f;
    hand.use = 0.0f;
    P.events |= EV_ITEM_USE;
  }
  if (in->restart_pressed) {
    if (P.won)
      game_reset_run();
    else
      respawn(false);
    return;
  }

  // Thick fog spells on a slow timer.
  P.fog_timer -= dt;
  if (!GAME_FOG_EVENTS) {
    P.fog_target = level_fog_density;
  } else if (P.fog_timer <= 0.0f && !P.won) {
    P.thick = !P.thick;
    P.fog_target = P.thick ? FOG_THICK : level_fog_density;
    P.fog_timer = P.thick ? 9.0f + (float)(hash2((int)P.elapsed, 1, 5) % 6) : 30.0f + (float)(hash2((int)P.elapsed, 2, 5) % 30);
    P.events |= P.thick ? EV_FOG_THICK : EV_FOG_CLEAR;
    set_msg(P.thick ? "ТУМАН ГУЩЕЕТ" : "ТУМАН ОТСТУПАЕТ", 2.0f, false);
  }
  P.fog_density = lerpf(P.fog_density, P.fog_target, clampf(dt * 0.7f, 0.0f, 1.0f));

  View v;
  make_view(&v);
  fx_step(&v, dt, world_floor(V3(v.eye[0], v.eye[1] + 14.0f, v.eye[2]), 13.5f) > v.eye[1]);
  if (P.won) {
    hand.raise = 1.0f; // hands down: it is over
    step_win(dt);
    return;
  }

  // Walk.
  float fwd[2] = { v.right[2], -v.right[0] }, mx = clampf(in->move_x, -1.0f, 1.0f), my = clampf(in->move_y, -1.0f, 1.0f);
  float want[2] = { v.right[0] * mx + fwd[0] * my, v.right[2] * mx + fwd[1] * my };
  float len = hypotf(want[0], want[1]);
  if (len > 1.0f) {
    want[0] /= len;
    want[1] /= len;
  }
  bool cart_run = P.item == ITEM_CART && in->use_held && P.grounded;
  if (P.grounded) {
    float k = clampf(dt * (cart_run ? 5.0f : 11.0f), 0.0f, 1.0f), top = cart_run ? 11.0f : 5.4f;
    P.vel[0] = lerpf(P.vel[0], want[0] * top, k);
    P.vel[2] = lerpf(P.vel[2], want[1] * top, k);
  } else {
    P.vel[0] += want[0] * 9.0f * dt;
    P.vel[2] += want[1] * 9.0f * dt;
    if (hypotf(P.vel[0], P.vel[2]) > 8.5f) { // bursts of the crowbar and the cart die down
      P.vel[0] *= 1.0f - 0.5f * dt;
      P.vel[2] *= 1.0f - 0.5f * dt;
    }
  }

  // Gravity, and the jet against it.
  P.vel[1] = fmaxf(P.vel[1] - 22.0f * dt, -30.0f);
  P.spraying = P.item == ITEM_EXTINGUISHER && in->use_held && P.pressure > 0.0f;
  if (P.spraying) {
    P.vel[1] = fminf(P.vel[1] + 31.0f * dt, 4.6f);
    P.pressure = fmaxf(P.pressure - 32.0f * dt, 0.0f);
    P.pressure_delay = 0.45f;
    hand.use = 0.8f;
  } else {
    P.pressure_delay -= dt;
    if (P.pressure_delay <= 0.0f)
      P.pressure = fminf(P.pressure + 48.0f * dt, 100.0f);
  }

  // Jump: buffered, and forgiving just past an edge.
  P.jump_buf = in->jump ? 0.12f : P.jump_buf - dt;
  P.coyote = P.grounded ? 0.12f : P.coyote - dt;
  if (P.jump_buf > 0.0f && P.coyote > 0.0f) {
    P.vel[1] = 8.8f;
    P.grounded = false;
    P.coyote = P.jump_buf = 0.0f;
    P.events |= EV_JUMP;
    fx_steps(P.pos);
  }

  if (P.item == ITEM_CROWBAR && in->use_pressed && P.use_cd <= 0.0f) {
    hand.use = 1.0f; // the swing plays even when it hits nothing
    strike(&v);
  }
  if (P.item == ITEM_CART && in->use_held)
    hand.use = 0.8f;

  bool was_grounded = P.grounded;
  P.grounded = false;
  move_axis(0, P.vel[0] * dt);
  move_axis(2, P.vel[2] * dt);
  move_axis(1, P.vel[1] * dt);
  if (!P.grounded && was_grounded && P.vel[1] <= 0.0f) {
    // Walking down stairs: stay on them instead of hopping from step to step.
    float drop = P.pos[1];
    for (int i = 0; i < 9; i++) {
      float fall = drop - world_floor(V3(P.pos[0] + RADIUS * 0.95f * (float)(i % 3 - 1), drop, P.pos[2] + RADIUS * 0.95f * (float)(i / 3 - 1)), STEP_UP);
      if (fall < STEP_UP)
        P.grounded = true;
    }
    if (P.grounded) {
      float before = P.pos[1];
      P.vel[1] = -1.0f;
      move_axis(1, -STEP_UP);
      P.eye_lag = clampf(P.eye_lag + (before - P.pos[1]), -0.7f, 0.7f);
      P.vel[1] = 0.0f;
    }
  }
  P.air_time = P.grounded ? 0.0f : P.air_time + dt;

  // Steps and the sway of the hands.
  float speed = hypotf(P.vel[0], P.vel[2]);
  if (P.grounded && speed > 1.2f) {
    P.step_acc += speed * dt;
    hand.bob += dt * speed * 1.35f;
    if (P.step_acc > 2.3f) {
      P.step_acc = 0.0f;
      P.events |= EV_STEP;
      fx_steps(P.pos);
    }
  }
  float sk = clampf(dt * 9.0f, 0.0f, 1.0f);
  hand.sway_x = lerpf(hand.sway_x, clampf(in->look_dx / dt * 0.012f + 0.0f, -0.035f, 0.035f), sk);
  hand.sway_y = lerpf(hand.sway_y, clampf(in->look_dy / dt * 0.012f + P.vel[1] * 0.0018f, -0.035f, 0.035f), sk);
  hand.item = P.item;
  hand.spraying = P.spraying;
  hand.pressure = P.pressure;
  hand.speed = speed;
  hand.grounded = P.air_time < 0.12f;
  hand.flash = P.flash;
  if (P.spraying) {
    float nozzle[3], dir[3];
    make_view(&v);
    items_nozzle(&v, &hand, nozzle, dir);
    fx_jet(nozzle, dir, P.vel, dt);
  }
  P.surface = false;
  if (P.item == ITEM_CROWBAR) {
    float n[3];
    P.surface = P.use_cd <= 0.0f && probe_surface(n, 0.24f);
  }

  // A failing tube spits sparks now and then, if the player is near it.
  P.shock -= dt;
  if (P.shock <= 0.0f) {
    P.shock = 1.1f + (float)(hash2((int)(P.elapsed * 3.0f), 4, 9) % 40) * 0.1f;
    for (int i = 0; i < lamp_count; i++) {
      const float *l = lamps[i].pos;
      if (lamps[i].flicker && hypotf(l[0] - P.pos[0], l[2] - P.pos[2]) < 22.0f && fabsf(l[1] - P.pos[1]) < 14.0f)
        fx_spark_shower(l);
    }
  }

  // Checkpoints, pickups, the train, the abyss.
  for (int i = P.checkpoint + 1; i < cp_count; i++) {
    float dx = P.pos[0] - cps[i].pos[0], dy = P.pos[1] - cps[i].pos[1], dz = P.pos[2] - cps[i].pos[2];
    if (dx * dx + dz * dz > 7.0f || dy < -1.5f || dy > 3.0f)
      continue;
    P.checkpoint = i;
    P.way = first_waypoint(i);
    P.events |= EV_CHECKPOINT;
    set_msg("КОНТРОЛЬНАЯ ТОЧКА", 2.0f, false);
  }
  follow_route();
  for (int i = 0; i < pickup_count; i++) {
    Pickup *k = &pickups[i];
    float dx = P.pos[0] - k->pos[0], dy = P.pos[1] + 0.9f - k->pos[1], dz = P.pos[2] - k->pos[2];
    bool near = dx * dx + dy * dy + dz * dz < 1.7f;
    if (near && !k->near && P.item != k->item)
      pickup_item(k->item, k->pos);
    k->near = near;
  }
  if (level_win_mode != LEVEL_WIN_NONE && hypotf(P.pos[0] - train_door[0], P.pos[2] - train_door[2]) < 1.5f && fabsf(P.pos[1] - train_door[1]) < 1.5f) {
    P.won = true;
    P.win_time = P.elapsed;
    P.spraying = hand.spraying = false;
    P.msg_timer = 0.0f;
    P.events |= EV_WIN;
    return;
  }
  if (P.pos[1] < level_kill_y) {
    respawn(false);
    return;
  }
  if (GAME_OBSERVER_HUNT && step_observers(&v, dt))
    respawn(true);
}

// ---------------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------------
// A tapered upright prism: half widths and depths at the bottom and the top.
static void figure_part(Quads *q, const float at[3], const float r[3], float y0, float y1, const float lo[2], const float hi[2], float shift, float lean)
{
  static const int side[5][4] = { { 0, 1, 5, 4 }, { 1, 2, 6, 5 }, { 2, 3, 7, 6 }, { 3, 0, 4, 7 }, { 4, 5, 6, 7 } };
  float c[8][3];
  for (int i = 0; i < 8; i++) {
    const float *half = i < 4 ? lo : hi;
    float a = (i % 4 == 1 || i % 4 == 2 ? half[0] : -half[0]) + shift + (i < 4 ? 0 : lean), b = i % 4 < 2 ? half[1] : -half[1];
    c[i][0] = at[0] + r[0] * a - r[2] * b;
    c[i][1] = at[1] + (i < 4 ? y0 : y1);
    c[i][2] = at[2] + r[2] * a + r[0] * b;
  }
  static const float black[4] = { 0.05f, 0.05f, 0.06f, 1 };
  for (int f = 0; f < 5; f++) {
    float quad[4][3];
    for (int i = 0; i < 4; i++)
      memcpy(quad[i], c[side[f][i]], sizeof quad[i]);
    quad_flat(q, quad, N_SHADE, T_CONCRETE_D, black);
  }
}

static void draw_observer(Quads *q, const Observer *o, const View *v)
{
  float r[3] = { v->eye[2] - o->pos[2], 0, o->pos[0] - v->eye[0] }; // always turned to the player
  norm3(r);
  figure_part(q, o->pos, r, 0.0f, 0.95f, (const float[2]){ 0.07f, 0.09f }, (const float[2]){ 0.10f, 0.11f }, -0.11f, 0.0f);
  figure_part(q, o->pos, r, 0.0f, 0.95f, (const float[2]){ 0.07f, 0.09f }, (const float[2]){ 0.10f, 0.11f }, 0.11f, 0.0f);
  figure_part(q, o->pos, r, 0.60f, 1.35f, (const float[2]){ 0.27f, 0.16f }, (const float[2]){ 0.22f, 0.13f }, 0.0f, 0.0f); // coat
  figure_part(q, o->pos, r, 1.35f, 1.78f, (const float[2]){ 0.22f, 0.13f }, (const float[2]){ 0.27f, 0.11f }, 0.0f, 0.0f);
  figure_part(q, o->pos, r, 0.45f, 1.74f, (const float[2]){ 0.035f, 0.05f }, (const float[2]){ 0.055f, 0.07f }, -0.33f, 0.04f); // arms, too long
  figure_part(q, o->pos, r, 0.45f, 1.74f, (const float[2]){ 0.035f, 0.05f }, (const float[2]){ 0.055f, 0.07f }, 0.33f, -0.04f);
  figure_part(q, o->pos, r, 1.78f, 1.88f, (const float[2]){ 0.06f, 0.06f }, (const float[2]){ 0.06f, 0.06f }, 0.0f, 0.0f);
  figure_part(q, o->pos, r, 1.86f, 2.02f, (const float[2]){ 0.08f, 0.10f }, (const float[2]){ 0.115f, 0.12f }, 0.0f, 0.0f);
  figure_part(q, o->pos, r, 2.02f, 2.17f, (const float[2]){ 0.115f, 0.12f }, (const float[2]){ 0.08f, 0.09f }, 0.0f, 0.0f);
}

static void blob_shadow(Quads *q, const float at[3], float size, float alpha)
{
  float y = world_floor(at, 4.0f);
  if (y < -999.0f)
    return;
  float quad[4][3] = { { at[0] - size, y + 0.02f, at[2] + size }, { at[0] + size, y + 0.02f, at[2] + size }, { at[0] + size, y + 0.02f, at[2] - size },
                       { at[0] - size, y + 0.02f, at[2] - size } };
  quad_flat(q, quad, N_DECAL, T_PUFF, (const float[4]){ 0, 0, 0, alpha * clampf(1.0f - (at[1] - y) / 4.0f, 0.0f, 1.0f) });
}

static bool in_view(const float p[3], float r, const float eye[3], float far)
{
  return hypotf(p[0] - eye[0], p[2] - eye[2]) < far && view_sees(V3(p[0] - r, p[1] - r, p[2] - r), V3(p[0] + r, p[1] + r, p[2] + r));
}

// The fog itself, seen where there is nothing else: a black box far out, which
// the shader turns into the fog of that direction.
static void draw_panorama(Quads *q,const View *v)
{
  const int nx=40,ny=20;const float r=120.0f,yaw=assets_sky_yaw();
  for(int y=0;y<ny;y++)for(int x=0;x<nx;x++){
    float p[4][3],n[4][3]={{0}},uv[4][2],col[4][4];
    for(int j=0;j<4;j++){
      float u=(float)(x+(j==1||j==2))/nx,t=(float)(y+(j>=2))/ny;
      float lon=u*2*(float)M_PI+yaw,lat=(0.5f-t)*(float)M_PI,coslat=cosf(lat);
      p[j][0]=v->eye[0]+sinf(lon)*coslat*r;p[j][1]=v->eye[1]+sinf(lat)*r;p[j][2]=v->eye[2]-cosf(lon)*coslat*r;
      uv[j][0]=u;uv[j][1]=t;for(int k=0;k<4;k++)col[j][k]=1;
    }
    quad_add(q,p,n,uv,col);
  }
}

static void draw_sky(Quads *q, const View *v)
{
  static const uint8_t side[6][4] = { { 0, 1, 3, 2 }, { 4, 5, 7, 6 }, { 0, 1, 5, 4 }, { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 3, 7, 5 } };
  const float r = 130.0f, black[4] = { 0, 0, 0, 1 };
  for (int f = 0; f < 6; f++) {
    float c[4][3];
    for (int i = 0; i < 4; i++)
      for (int k = 0; k < 3; k++)
        c[i][k] = v->eye[k] + (side[f][i] >> k & 1 ? r : -r);
    quad_flat(q, c, V3(0, 1, 0), T_BLACK, black);
  }
}

// What passes the open door once the train has left the map: an embankment,
// poles with lamps, bushes, over and over.
static void draw_ride(Quads *solid, Quads *fx)
{
  if (train_offset < 14.0f)
    return;
  float edge = 126.0f, eye = P.pos[0];
  for (int i = -10; i <= 10; i++)
    for (int j = 0; j < 9; j++) {
      float x = (floorf(eye / 3.0f) + (float)i) * 3.0f, z = -114.0f + 3.0f * (float)j, y0 = 33.4f - 0.22f * (float)j;
      if (x < edge)
        continue;
      float c[4][3] = { { x, y0 - 0.22f, z + 3 }, { x + 3, y0 - 0.22f, z + 3 }, { x + 3, y0, z }, { x, y0, z } };
      float dim = 0.62f + 0.1f * (float)(hash2((int)(x / 3.0f), j, 5) % 4);
      quad_flat(solid, c, V3(0, 1, 0), T_GROUND, (const float[4]){ dim, dim, dim, 1 });
    }
  for (int i = -3; i <= 3; i++) {
    float x = (floorf(eye / 16.0f) + (float)i) * 16.0f, z = -109.5f;
    if (x < edge)
      continue;
    static const float dark[4] = { 0.5f, 0.5f, 0.52f, 1 };
    float pole[4][3] = { { x - 0.11f, 32, z }, { x + 0.11f, 32, z }, { x + 0.08f, 39.5f, z }, { x - 0.08f, 39.5f, z } };
    float arm[4][3] = { { x, 39.2f, z }, { x, 39.35f, z }, { x, 39.5f, z - 1.6f }, { x, 39.35f, z - 1.6f } };
    quad_flat(solid, pole, V3(0, 0, -1), T_CONCRETE_D, dark);
    quad_flat(solid, arm, V3(1, 0, 0), T_CONCRETE_D, dark);
    float glow[4][3] = { { x - 1.3f, 38.1f, z - 1.6f }, { x + 1.3f, 38.1f, z - 1.6f }, { x + 1.3f, 40.7f, z - 1.6f }, { x - 1.3f, 40.7f, z - 1.6f } };
    quad_flat(fx, glow, N_GLOW, T_GLOW, (const float[4]){ 1.0f, 0.62f, 0.26f, 0.8f });
    for (int b = 0; b < 3; b++) {
      float bx = x + 3.0f + 4.4f * (float)b, bz = -106.0f + 0.03f * (float)hash2((int)bx, b, 7);
      float bush[4][3] = { { bx - 1.7f, 31.6f, bz }, { bx + 1.7f, 31.6f, bz }, { bx + 1.7f, 35.2f, bz }, { bx - 1.7f, 35.2f, bz } };
      quad_flat(fx, bush, N_DECAL, T_BRANCH, (const float[4]){ 0.5f, 0.5f, 0.5f, 1 });
    }
  }
}

static const char *objective_text(void)
{
  static const char *const text[7] = { "МОСТ К МАГНИТУ",     "НАВЕРХ ЗА МАГНИТ", "КРАСНОЕ И БЕЛОЕ", "НА КРЫШУ",
                                       "СВЕТОФОР", "ЭЛЕКТРИЧКА",       "ЭЛЕКТРИЧКА" };
  if (!level_legacy_objectives) return P.won ? "УРОВЕНЬ ПРОЙДЕН" : level_objective;
  return P.won ? "ПОЕХАЛИ" : text[P.checkpoint < 6 ? P.checkpoint : 6];
}

bool game_debug_target(float out[3])
{
  if (P.won || route_count == 0)
    return false;
  memcpy(out, route[P.way].pos, 3 * sizeof(float));
  out[1] += 1.3f;
  return true;
}

void game_build_frame(GameFrame *frame, float aspect)
{
  View v;
  make_view(&v);
  Quads q[GAME_CHUNKS];
  for (int i = 0; i < GAME_CHUNKS; i++) {
    GameChunk *c = &frame->chunk[i];
    c->vert_count = c->index_count = 0;
    q[i] = (Quads){ c->verts, c->indices, 0, 0, GAME_CHUNK_VERTS, false };
  }
  // 4.4 / density: the fog has eaten 98.8% by there.
  world_frame(frame, v.eye, v.fwd, aspect, 4.4f / fmaxf(P.fog_density, 0.01f));
  world_dynamic(&q[GAME_SOLID]);
  if (level_win_mode == LEVEL_WIN_TRAIN && level_legacy_objectives)
    draw_ride(&q[GAME_SOLID], &q[GAME_FX]);
  for (int i = 0; i < pickup_count; i++) {
    const Pickup *k = &pickups[i];
    if (P.item == k->item || !in_view(k->pos, 1.4f, v.eye, 40.0f))
      continue;
    float at[3] = { k->pos[0], k->pos[1] + (k->item == ITEM_CART ? 0.0f : sinf(P.elapsed * 2.2f + k->phase) * 0.09f), k->pos[2] }, l[3];
    world_light(at, l);
    items_pickup(&q[GAME_SOLID], k->item, at, k->item == ITEM_CART ? 1.1f : P.elapsed * 1.1f + k->phase, l, v.eye);
    blob_shadow(&q[GAME_FX], k->pos, k->item == ITEM_CART ? 0.8f : 0.45f, 0.6f);
    float halo[4] = { 1.0f, 0.72f, 0.30f, 0.20f + 0.06f * sinf(P.elapsed * 3.0f) }, c[4][3];
    for (int j = 0; j < 4; j++)
      for (int a = 0; a < 3; a++)
        c[j][a] = at[a] + (j == 1 || j == 2 ? 0.9f : -0.9f) * v.right[a] + (j >= 2 ? 0.9f : -0.9f) * v.up[a] + v.fwd[a] * 0.4f;
    quad_flat(&q[GAME_FX], c, N_GLOW, T_GLOW, halo);
  }
  for (int i = 0; i < observer_count; i++)
    if (in_view(V3(observers[i].pos[0], observers[i].pos[1] + 1.1f, observers[i].pos[2]), 1.2f, v.eye, 45.0f)) {
      draw_observer(&q[GAME_SOLID], &observers[i], &v);
      blob_shadow(&q[GAME_FX], observers[i].pos, 0.6f, 0.7f);
    }
  if(game_sky_pixels())draw_panorama(&q[GAME_SKY],&v);
  else draw_sky(&q[GAME_SOLID], &v);
  fx_draw(&q[GAME_FX], &v, P.elapsed);
  world_light(V3(v.eye[0], v.eye[1] - 0.3f, v.eye[2]), hand.light);
  items_view(&q[GAME_HAND], &v, &hand);

  float target[3];
  HudState h;
  memset(&h, 0, sizeof h);
  h.view = &v;
  h.aspect = aspect;
  h.hand = &hand;
  h.item_name = game_item_name(P.item);
  h.height = P.pos[1];
  h.checkpoint = P.checkpoint;
  h.checkpoints = cp_count;
  h.objective = objective_text();
  h.hint = route_count ? route[P.way].hint : "";
  if (game_debug_target(target)) {
    h.target = target;
    h.target_dist = hypotf(hypotf(target[0] - v.eye[0], target[1] - v.eye[1]), target[2] - v.eye[2]);
  }
  h.elapsed = P.elapsed;
  h.won_time = P.elapsed - P.win_time;
  h.deaths = P.deaths;
  h.flash = P.flash;
  h.won = P.won;
  h.ready = P.item == ITEM_CART ? hand.speed > BREAK_SPEED : P.surface;
  h.moving = hand.speed > 1.5f;
  h.msg = P.msg;
  h.msg_timer = P.msg_timer;
  h.msg_age = P.msg_age;
  h.msg_red = P.msg_red;
  hud_draw(&q[GAME_HUD], &h);
  if(game_debug_visible())hud_debug(&q[GAME_HUD]);
  if(menu_open)hud_map_menu(&q[GAME_HUD],&map_catalog,menu_selected,menu_message,menu_loading);

  for (int i = 0; i < GAME_CHUNKS; i++) {
    frame->chunk[i].vert_count = q[i].vert_count;
    frame->chunk[i].index_count = q[i].index_count;
  }
}

// ---------------------------------------------------------------------------
// Public accessors and debug helpers
// ---------------------------------------------------------------------------
const char *game_item_name(int item)
{
  static const char *const name[4] = { "", "ЛОМ", "ОГНЕТУШИТЕЛЬ", "ТЕЛЕЖКА" };
  return item >= 0 && item < 4 ? name[item] : "";
}

void game_player_state(GamePlayerState *out)
{
  View v;
  make_view(&v);
  memset(out, 0, sizeof *out);
  memcpy(out->pos, P.pos, sizeof P.pos);
  memcpy(out->vel, P.vel, sizeof P.vel);
  out->yaw = P.yaw;
  out->pitch = P.pitch;
  out->eye_height = v.eye[1] - P.pos[1];
  out->grounded = P.grounded;
  out->item = P.item;
  out->pressure = P.pressure;
  out->spraying = P.spraying;
  out->flashlight = P.flash;
  out->checkpoint = P.checkpoint;
  out->deaths = P.deaths;
  out->won = P.won;
  out->fog_density = P.fog_density;
  out->speed = hypotf(P.vel[0], P.vel[2]);
}

uint32_t game_poll_events(void)
{
  uint32_t e = P.events;
  P.events = EV_NONE;
  return e;
}

int game_checkpoint_count(void) { return cp_count; }
int game_debug_particles(void) { return fx_count(); }

void game_debug_set_pose(float x, float y, float z, float yaw, float pitch)
{
  P.pos[0] = x;
  P.pos[1] = y;
  P.pos[2] = z;
  P.vel[0] = P.vel[1] = P.vel[2] = 0.0f;
  P.yaw = yaw;
  P.pitch = pitch;
  P.grounded = false;
  P.eye_lag = P.dip = 0.0f;
}

void game_debug_give_item(int item)
{
  P.item = hand.item = item;
  hand.raise = 0.0f;
  P.pressure = hand.pressure = 100.0f;
}

void game_debug_teleport_checkpoint(int index)
{
  if (index < 0 || index >= cp_count)
    return;
  P.checkpoint = index;
  place_at_checkpoint();
}

bool game_debug_boards_broken(void)
{
  for (int i = 0; i < box_count; i++)
    if (boxes[i].kind == BK_BOARDS && boxes[i].broken)
      return true;
  return false;
}
