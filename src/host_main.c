// Host simulator for PANELKA: software-renders the same GameFrame the Xbox
// backend draws (same mesh, atlas, blending and shader arithmetic), plus
// scripted self-tests of the game logic. No SDL needed: renders PPM frames.
//
//   panelka-host selftest        logic checks (PASS/FAIL lines)
//   panelka-host shots <dir>     landmark screenshots (PPM)
//   panelka-host shoot <file.ppm> <x y z yaw_deg pitch_deg> [item] [flash] [steps] [use]
//   panelka-host walk <dir>      screenshots from every waypoint of the route
//   panelka-host menushot <levels-dir> <file.ppm>
//   panelka-host atlas <file.ppm>
#include "retro.h"
#include "world.h" // the tests look at the map itself

#include <stdio.h>
#include <stdlib.h>

#define W 1280
#define H 720
#define FOV_Y 1.0f
#define NEAR_Z 0.08f // as perspective_matrix in main_xsdk.c

static const float FOG_RGB[3] = { 0.46f, 0.48f, 0.49f }; // as push.fog in main_xsdk.c

static float fb[W * H * 3];
static float zb[W * H]; // 1/z: bigger = nearer
static float cam_eye[3], cam_right[3], cam_up[3], cam_fwd[3];
static float fog_density;
static LevelBake host_lightmap; /* non-owning texture view, refreshed per frame */
static bool flash_on;
static bool depth_test, depth_write, blending, flat_view, sky_pass;

enum { A_U, A_V, A_R, A_G, A_B, A_A, A_NX, A_NY, A_NZ, A_WX, A_WY, A_WZ, A_LU, A_LV, ATTRS };
typedef struct {
  float sx, sy, vw; // screen x, y, 1/view-z
  float at[ATTRS];
} RV;

static float view_z(const GameVertex *v)
{
  float rel[3] = { v->pos[0] - cam_eye[0], v->pos[1] - cam_eye[1], v->pos[2] - cam_eye[2] };
  return dot3(rel, cam_fwd);
}

// Clips a triangle to the near plane as the GPU does; returns 0, 3 or 4 corners.
static int clip_near(const GameVertex *const tri[3], GameVertex out[4])
{
  int n = 0;
  for (int i = 0; i < 3; i++) {
    const GameVertex *a = tri[i], *b = tri[(i + 1) % 3];
    float za = view_z(a) - NEAR_Z, zb_ = view_z(b) - NEAR_Z;
    if (za >= 0.0f)
      out[n++] = *a;
    if ((za >= 0.0f) != (zb_ >= 0.0f)) {
      float t = za / (za - zb_);
      const float *fa = (const float *)a, *fb_ = (const float *)b;
      float *fo = (float *)&out[n++];
      for (size_t k = 0; k < sizeof(GameVertex) / sizeof(float); k++)
        fo[k] = fa[k] + (fb_[k] - fa[k]) * t;
    }
  }
  return n;
}

static void project(const GameVertex *v, RV *out)
{
  if (flat_view) {
    out->sx = v->pos[0] * (float)W / GAME_HUD_W;
    out->sy = v->pos[1] * (float)H / GAME_HUD_H;
    out->vw = 1.0f;
  } else {
    float rel[3] = { v->pos[0] - cam_eye[0], v->pos[1] - cam_eye[1], v->pos[2] - cam_eye[2] };
    float vz = fmaxf(dot3(rel, cam_fwd), NEAR_Z * 0.5f), f = 1.0f / tanf(FOV_Y * 0.5f);
    out->sx = (dot3(rel, cam_right) / vz * f / ((float)W / (float)H) * 0.5f + 0.5f) * (float)W;
    out->sy = (0.5f - dot3(rel, cam_up) / vz * f * 0.5f) * (float)H;
    out->vw = 1.0f / vz;
  }
  memcpy(&out->at[A_U], v->uv, sizeof v->uv);
  memcpy(&out->at[A_R], v->color, sizeof v->color);
  memcpy(&out->at[A_NX], v->normal, sizeof v->normal);
  memcpy(&out->at[A_WX], v->pos, sizeof v->pos);
  memcpy(&out->at[A_LU], v->light_uv, sizeof v->light_uv);
}

// panel.frag, line for line.
static void shade(const float *at, float o[4], int px, int py)
{
  int tx = (int)(clampf(at[A_U], 0.0f, 0.9999f) * GAME_ATLAS_SIZE), ty = (int)(clampf(at[A_V], 0.0f, 0.9999f) * GAME_ATLAS_SIZE);
  uint32_t texel;
  if(sky_pass && game_sky_pixels()) {
    tx=(int)(clampf(at[A_U],0,0.99999f)*1024);ty=(int)(clampf(at[A_V],0,0.99999f)*512);
    texel=game_sky_pixels()[ty*1024+tx];
  } else texel=game_atlas()[ty * GAME_ATLAS_SIZE + tx];
  float tex[4] = { (float)((texel >> 16) & 255) / 255.0f, (float)((texel >> 8) & 255) / 255.0f, (float)(texel & 255) / 255.0f, (float)(texel >> 24) / 255.0f };
  const float *n = &at[A_NX];
  float col[3], ray[3], fog[3], alpha = tex[3] * at[A_A];
  for (int k = 0; k < 3; k++) {
    col[k] = tex[k] * at[A_R + k];
    ray[k] = at[A_WX + k] - cam_eye[k];
  }
  float dist = fmaxf(norm3(ray), 0.001f), air = expf(-dist * fog_density);
  for (int k = 0; k < 3; k++)
    fog[k] = FOG_RGB[k] * (1.0f + ray[1] * (ray[1] > 0.0f ? 0.16f : 0.62f));
  if (n[1] > 4.0f) {
    for (int k = 0; k < 3; k++)
      o[k] = col[k] * alpha * (0.2f + 0.8f * air);
    o[3] = 0.0f;
  } else if (n[1] < -1.5f) {
    for (int k = 0; k < 3; k++)
      o[k] = lerpf(fog[k], col[k], 0.72f + 0.28f * air);
    o[3] = 1.0f;
  } else if (dot3(n, n) < 0.01f) {
    for (int k = 0; k < 3; k++)
      o[k] = col[k] * alpha;
    o[3] = alpha;
  } else {
    if (at[A_LU] > 0 && at[A_LV] > 0) {
      float light[3]; lighting_sample(host_lightmap.pixels ? &host_lightmap : NULL, at[A_LU], at[A_LV], light);
      for (int k = 0; k < 3; k++) col[k] *= light[k];
    }
    static const float warm[3] = { 1.0f, 0.93f, 0.78f };
    float decal = n[1] > 2.0f ? 1.0f : 0.0f, shine = (1.0f - tex[3]) * (1.0f - decal);
    float top = fmaxf(fmaxf(at[A_R], at[A_G]), fmaxf(at[A_B], 0.2f));
    float facing = lerpf(clampf(0.25f - 0.75f * dot3(n, ray), 0.0f, 1.0f), 0.18f, decal);
    float cone = dot3(ray, cam_fwd), spot = clampf((cone - 0.80f) * 6.5f, 0.0f, 1.0f);
    spot = spot * spot * 0.85f + clampf(cone, 0.0f, 1.0f) * 0.12f;
    float beam = (flash_on ? 1.0f : 0.0f) * spot * facing * fminf(0.9f + 0.36f * dist, 2.7f) / (1.0f + dist * (0.05f + 0.006f * dist));
    alpha = lerpf(1.0f, alpha, decal);
    for (int k = 0; k < 3; k++) {
      col[k] += tex[k] * at[A_R + k] / top * warm[k] * beam;
      col[k] = lerpf(col[k], tex[k] * 1.12f, shine);
      float lit = lerpf(fog[k], col[k], lerpf(air, 1.0f, shine * 0.35f));
      o[k] = (decal < 0.5f ? retro_channel(lit, px, py) : lit) * alpha;
    }
    o[3] = alpha;
  }
}

static uint64_t shaded_pixels;

static void draw_tri(const RV *a, const RV *b, const RV *c)
{
  float area = (b->sx - a->sx) * (c->sy - a->sy) - (c->sx - a->sx) * (b->sy - a->sy);
  if (fabsf(area) < 1e-6f)
    return;
  int x0 = (int)fmaxf(floorf(fminf(a->sx, fminf(b->sx, c->sx))), 0), x1 = (int)fminf(ceilf(fmaxf(a->sx, fmaxf(b->sx, c->sx))), W - 1);
  int y0 = (int)fmaxf(floorf(fminf(a->sy, fminf(b->sy, c->sy))), 0), y1 = (int)fminf(ceilf(fmaxf(a->sy, fmaxf(b->sy, c->sy))), H - 1);
  for (int y = y0; y <= y1; y++) {
    for (int x = x0; x <= x1; x++) {
      float px = (float)x + 0.5013f, py = (float)y + 0.5007f; // off the exact centre: no pixel lies on two triangles
      float w0 = ((b->sx - px) * (c->sy - py) - (c->sx - px) * (b->sy - py)) / area;
      float w1 = ((c->sx - px) * (a->sy - py) - (a->sx - px) * (c->sy - py)) / area;
      float w2 = 1.0f - w0 - w1;
      if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f)
        continue;
      float iw = w0 * a->vw + w1 * b->vw + w2 * c->vw;
      int idx = y * W + x;
      if (iw <= 0.0f || (depth_test && iw < zb[idx]))
        continue;
      if (depth_write)
        zb[idx] = iw;
      float at[ATTRS], o[4];
      float k0 = w0 * a->vw / iw, k1 = w1 * b->vw / iw, k2 = w2 * c->vw / iw;
      for (int k = 0; k < ATTRS; k++)
        at[k] = k0 * a->at[k] + k1 * b->at[k] + k2 * c->at[k];
      shade(at, o, x, y);
      shaded_pixels++;
      for (int k = 0; k < 3; k++)
        fb[idx * 3 + k] = clampf(clampf(o[k], 0.0f, 1.0f) + (blending ? fb[idx * 3 + k] * (1.0f - clampf(o[3], 0.0f, 1.0f)) : 0.0f), 0.0f, 1.0f);
    }
  }
}

static void draw(const GameVertex *verts, const uint32_t *indices, uint32_t count)
{
  for (uint32_t i = 0; i + 2 < count; i += 3) {
    const GameVertex *tri[3] = { &verts[indices[i]], &verts[indices[i + 1]], &verts[indices[i + 2]] };
    GameVertex poly[4];
    RV rv[4];
    int n = 3;
    if (flat_view)
      for (int k = 0; k < 3; k++)
        poly[k] = *tri[k];
    else
      n = clip_near(tri, poly);
    for (int k = 0; k < n; k++)
      project(&poly[k], &rv[k]);
    for (int k = 2; k < n; k++)
      draw_tri(&rv[0], &rv[k - 1], &rv[k]);
  }
}

static void pass(bool test, bool write, bool blend, bool flat)
{
  depth_test = test;
  depth_write = write;
  blending = blend;
  flat_view = flat;
}

static void draw_ranges(const GameRange *r, uint32_t n)
{
  GameMesh mesh;
  game_world_mesh(&mesh);
  for (uint32_t i = 0; i < n; i++)
    draw(mesh.verts, mesh.indices + r[i].first, r[i].count);
}

static void draw_chunk(const GameFrame *f, int i) { draw(f->chunk[i].verts, f->chunk[i].indices, f->chunk[i].index_count); }

static void render_frame(const GameFrame *frame)
{
  host_lightmap.pixels = (uint32_t *)game_lightmap_pixels(&host_lightmap.width, &host_lightmap.height);
  GamePlayerState st;
  game_player_state(&st);
  fog_density = st.fog_density;
  flash_on = st.flashlight;
  for (int k = 0; k < 3; k++)
    cam_eye[k] = st.pos[k] + (k == 1 ? st.eye_height : 0.0f);
  float cp = cosf(st.pitch);
  cam_fwd[0] = sinf(st.yaw) * cp;
  cam_fwd[1] = sinf(st.pitch);
  cam_fwd[2] = -cosf(st.yaw) * cp;
  cam_right[0] = cosf(st.yaw);
  cam_right[1] = 0.0f;
  cam_right[2] = sinf(st.yaw);
  cross3(cam_right, cam_fwd, cam_up);
  for (int i = 0; i < W * H; i++) {
    memcpy(&fb[i * 3], FOG_RGB, sizeof FOG_RGB);
    zb[i] = 0.0f;
  }
  // The order game.h asks for.
  sky_pass=true;pass(false,false,false,false);draw_chunk(frame,GAME_SKY);sky_pass=false;
  pass(true, true, false, false);
  draw_ranges(frame->solid, frame->solid_count);
  draw_chunk(frame, GAME_SOLID);
  pass(true, false, true, false);
  draw_ranges(frame->decal, frame->decal_count);
  draw_chunk(frame, GAME_FX);
  pass(true, true, false, false);
  draw_chunk(frame, GAME_HAND);
  pass(false, false, true, true);
  draw_chunk(frame, GAME_HUD);
}

static int write_ppm(const char *path)
{
  FILE *f = fopen(path, "wb");
  if (!f)
    return 0;
  static unsigned char bytes[W * H * 3];
  for (int i = 0; i < W * H * 3; i++)
    bytes[i] = (unsigned char)(fb[i] * 255.0f + 0.5f);
  fprintf(f, "P6\n%d %d\n255\n", W, H);
  fwrite(bytes, 1, sizeof bytes, f);
  fclose(f);
  printf("wrote %s\n", path);
  return 1;
}

static GameInput zero_input(void) { return (GameInput){ 0 }; }

static void step_n(const GameInput *in, int n)
{
  for (int i = 0; i < n; i++)
    game_step(in, 1.0f / 60.0f);
}

static GameFrame g_frame;

static int passed_, failed_;

static void check(const char *name, bool ok)
{
  printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
  if (ok)
    passed_++;
  else
    failed_++;
}

static GamePlayerState state(void)
{
  GamePlayerState st;
  game_player_state(&st);
  return st;
}

// Walks from waypoint to waypoint as a player who only follows the marker:
// turns to it and holds the stick forward. A jump is used only when stuck.
// Returns how many waypoints were reached.
static int follow_marker(int first, int last, bool hold_use, int *jumps)
{
  int reached = 0;
  for (int w = first; w <= last; w++) {
    const float *goal = route[w].pos;
    bool there = false;
    int stuck = 0;
    float best = 1e9f;
    for (int i = 0; i < 60 * 25 && !there; i++) {
      GamePlayerState st = state();
      float dx = goal[0] - st.pos[0], dz = goal[2] - st.pos[2], d = hypotf(dx, dz);
      there = (d < 1.0f && fabsf(st.pos[1] - goal[1]) < 1.0f) || st.won;
      if (d < best - 0.02f)
        best = d, stuck = 0;
      else
        stuck++;
      float turn = atan2f(dx, -dz) - st.yaw;
      turn -= floorf(turn / 6.2831853f + 0.5f) * 6.2831853f;
      GameInput in = zero_input();
      in.look_dx = clampf(turn, -0.12f, 0.12f);
      in.move_y = fabsf(turn) < 0.9f ? 1.0f : 0.0f;
      in.use_held = hold_use;
      if (stuck == 90) {
        in.jump = true;
        if (jumps)
          (*jumps)++;
        stuck = 0;
      }
      game_step(&in, 1.0f / 60.0f);
    }
    if (!there) {
      GamePlayerState st = state();
      printf("  route: waypoint %d (%.1f, %.1f, %.1f) not reached, stopped at (%.2f, %.2f, %.2f)\n", w, goal[0], goal[1], goal[2], st.pos[0], st.pos[1], st.pos[2]);
      return reached;
    }
    reached++;
  }
  return reached;
}

// Every quad of the static map, as built.
static uint32_t map_quads(const GameVertex **verts)
{
  GameMesh m;
  game_world_mesh(&m);
  *verts = m.verts;
  return m.vert_count / 4;
}

static int selftest(void)
{
  const GameInput idle = zero_input();
  {
    const uint32_t *a = game_atlas();
    uint64_t sum = 0;
    for (int i = 0; i < 8192; i++)
      sum += a[i] & 0xFFFFFF;
    check("atlas painted (non-zero texels)", sum > 0);
  }
  game_reset_run();
  step_n(&idle, 90);
  check("spawn: grounded on hall floor", state().grounded && fabsf(state().pos[1]) < 0.3f);
  {
    game_reset_run();
    step_n(&idle, 20);
    float peak = -1.0f;
    GameInput in = zero_input();
    in.jump = true;
    game_step(&in, 1.0f / 60.0f);
    in.jump = false;
    for (int i = 0; i < 90; i++) {
      game_step(&in, 1.0f / 60.0f);
      peak = fmaxf(peak, state().pos[1]);
    }
    printf("  jump: %.2f m\n", peak);
    check("jump clears 1.5 m", peak > 1.5f && peak < 2.0f);
  }
  {
    static const float cp_y[7] = { 0, 4.5f, 10.5f, 10.5f, 32, 32, 34.5f };
    bool ok = game_checkpoint_count() == 7;
    for (int i = 0; i < game_checkpoint_count() && i < 7; i++) {
      game_reset_run();
      game_debug_teleport_checkpoint(i);
      step_n(&idle, 120);
      GamePlayerState st = state();
      ok = ok && st.grounded && fabsf(st.pos[1] - cp_y[i]) < 0.3f;
    }
    check("all 7 checkpoints stand on solid ground", ok);
  }

  // The climb itself, on foot, by the marker alone.
  int first[8], boards = -1;
  for (int leg = 0, i = 0; leg < 7; leg++) {
    first[leg] = i;
    while (i < route_count && route[i].leg == leg)
      i++;
    first[leg + 1] = i;
  }
  for (int i = 0; i < route_count; i++)
    if (route[i].pos[0] < 84.0f)
      boards = i; // the last stop before the gate
  {
    int jumps = 0, want = first[1];
    game_reset_run();
    int got = follow_marker(0, want - 1, false, &jumps);
    printf("  hall to Magnit: %d of %d waypoints, %d jumps, checkpoint %d\n", got, want, jumps, state().checkpoint);
    check("on foot: hall -> bridge -> Magnit, no jumps", got == want && jumps == 0 && state().checkpoint == 1);
  }
  {
    int jumps = 0, want = first[3] - first[1];
    game_reset_run();
    game_debug_teleport_checkpoint(1);
    int got = follow_marker(first[1], first[3] - 1, false, &jumps);
    printf("  Magnit to Krasnoe: %d of %d waypoints, %d jumps, checkpoint %d\n", got, want, jumps, state().checkpoint);
    check("on foot: Magnit -> stairs -> gallery -> arch -> Krasnoe, no jumps", got == want && jumps == 0 && state().checkpoint == 3);
  }
  {
    int jumps = 0, want = first[5] - first[3];
    game_reset_run();
    game_debug_teleport_checkpoint(3);
    int got = follow_marker(first[3], first[5] - 1, false, &jumps);
    printf("  Krasnoe to Svetofor: %d of %d waypoints, %d jumps, checkpoint %d\n", got, want, jumps, state().checkpoint);
    check("on foot: Krasnoe -> shop roof -> scaffold -> roof -> Svetofor, no jumps", got == want && jumps == 0 && state().checkpoint == 5);
  }
  {
    int jumps = 0;
    game_reset_run();
    game_debug_teleport_checkpoint(5);
    int got = follow_marker(first[5], boards, false, &jumps);
    bool cart = state().item == ITEM_CART;
    GameInput in = zero_input();
    in.move_y = 1.0f;
    float turn = atan2f(90.0f - state().pos[0], 112.0f + state().pos[2]) - state().yaw;
    in.look_dx = turn;
    for (int i = 0; i < 90; i++) { // walking into the boards does nothing
      game_step(&in, 1.0f / 60.0f);
      in.look_dx = 0.0f;
    }
    check("boarded gate stops a walker", got == boards - first[5] + 1 && cart && state().pos[0] < 84.0f && !game_debug_boards_broken());
    game_debug_set_pose(74, 32.05f, -112, 1.5708f, 0);
    in.use_held = true;
    step_n(&in, 150);
    printf("  cart: x=%.2f boards=%d particles=%d\n", state().pos[0], (int)game_debug_boards_broken(), game_debug_particles());
    check("cart at speed breaks the boards and gets through", game_debug_boards_broken() && state().pos[0] > 84.5f);
    got = follow_marker(boards + 1, route_count - 1, false, &jumps);
    check("gate -> platform -> train: won", state().won && state().checkpoint == 6);
    step_n(&idle, 60 * 5);
    printf("  aboard: x=%.1f y=%.1f z=%.1f\n", state().pos[0], state().pos[1], state().pos[2]);
    check("the train leaves with the player aboard", state().pos[0] > 112.0f && fabsf(state().pos[1] - 34.5f) < 0.3f);
    game_build_frame(&g_frame, (float)W / (float)H);
    in = zero_input();
    in.restart_pressed = true;
    game_step(&in, 1.0f / 60.0f);
    check("START begins a new run", !state().won && state().checkpoint == 0 && !game_debug_boards_broken());
  }
  { // the marker always points somewhere sensible
    bool ok = true;
    for (int c = 0; c < game_checkpoint_count(); c++) {
      float at[3];
      game_reset_run();
      game_debug_teleport_checkpoint(c);
      step_n(&idle, 5);
      GamePlayerState st = state();
      ok = ok && game_debug_target(at) && hypotf(at[0] - st.pos[0], at[2] - st.pos[2]) < 45.0f;
    }
    check("marker points at a near waypoint from every checkpoint", ok);
  }

  // Items.
  game_reset_run();
  game_debug_set_pose(0, 3.0f, 20, 0, 0);
  game_debug_give_item(ITEM_CROWBAR);
  {
    GameInput in = zero_input();
    in.use_pressed = true;
    game_step(&in, 1.0f / 60.0f);
    check("crowbar in open air gives no boost", state().vel[1] < 1.0f);
  }
  game_reset_run();
  step_n(&idle, 60);
  game_debug_give_item(ITEM_CROWBAR);
  {
    GameInput in = zero_input();
    in.use_pressed = true;
    game_step(&in, 1.0f / 60.0f);
    check("crowbar on the floor: hop, sparks and dust", state().vel[1] > 3.0f && !state().grounded && game_debug_particles() > 10);
  }
  game_reset_run();
  {
    // Find the west wall of the hall, stand 5 cm from it.
    float x = -10.0f;
    while (x > -60.0f && !world_blocked(V3(x, 1.6f, 5.0f)))
      x -= 0.02f;
    game_debug_set_pose(x + 0.37f, 0.5f, 5.0f, -1.5708f, 0);
    game_debug_give_item(ITEM_CROWBAR);
    GameInput in = zero_input();
    in.use_pressed = true;
    game_step(&in, 1.0f / 60.0f);
    printf("  crowbar wall at x=%.2f: vx=%.2f vy=%.2f\n", x, state().vel[0], state().vel[1]);
    check("crowbar on a wall bounces away and up", state().vel[0] > 5.0f && state().vel[1] > 3.0f);
  }
  game_reset_run();
  game_debug_set_pose(0, 0.5f, 20, 0, 0);
  game_debug_give_item(ITEM_EXTINGUISHER);
  {
    GameInput in = zero_input();
    in.use_held = true;
    step_n(&in, 45);
    printf("  extinguisher: y=%.2f pressure=%.0f particles=%d\n", state().pos[1], state().pressure, game_debug_particles());
    check("extinguisher lifts >2 m in 0.75 s, with a visible jet", state().pos[1] > 2.0f && state().pos[1] < 14.0f && game_debug_particles() > 40);
    step_n(&idle, 60 * 4);
    check("the jet's cloud clears", game_debug_particles() < 5);
  }
  {
    // A pickup is taken once per approach, and Y swaps back on the spot.
    int found = -1;
    for (int i = 0; i < pickup_count; i++)
      if (pickups[i].item == ITEM_EXTINGUISHER && found < 0)
        found = i;
    game_reset_run();
    game_debug_give_item(ITEM_CROWBAR);
    game_debug_set_pose(pickups[found].pos[0], pickups[found].pos[1] - 1.0f, pickups[found].pos[2] - 0.6f, 0, 0);
    game_poll_events();
    int taken = 0;
    for (int i = 0; i < 120; i++) {
      game_step(&idle, 1.0f / 60.0f);
      taken += (game_poll_events() & EV_PICKUP) != 0;
    }
    bool got = state().item == ITEM_EXTINGUISHER;
    GameInput in = zero_input();
    in.swap_pressed = true;
    game_step(&in, 1.0f / 60.0f);
    step_n(&idle, 30);
    check("pickup fires once, Y swaps back while standing on it", taken == 1 && got && state().item == ITEM_CROWBAR);
  }

  // Rules.
  game_reset_run();
  game_debug_set_pose(observer_start[0][0] + 0.6f, 0, observer_start[0][2] + 0.6f, 3.1416f, 0);
  step_n(&idle, 30);
  check("dormant observer does not catch (hunt disabled)", state().deaths == 0);
  game_reset_run();
  game_debug_set_pose(0, -15, 20, 0, 0);
  step_n(&idle, 3);
  check("fall below kill height respawns", state().deaths >= 1);
  game_reset_run();
  {
    bool thick = false;
    float fog = state().fog_density;
    for (int i = 0; i < 1560; i++) {
      game_step(&idle, 1.0f / 60.0f);
      thick = thick || (game_poll_events() & EV_FOG_THICK);
    }
    check("thick-fog events dormant: density stays normal", !thick && fabsf(state().fog_density - fog) < 0.001f);
  }

  // The map as a mesh.
  {
    const GameVertex *v;
    uint32_t n = map_quads(&v), upright = 0, inverted = 0;
    float longest = 0.0f, extent = 0.0f;
    bool finite = true;
    for (uint32_t q = 0; q < n; q++, v += 4) {
      bool picture = v[0].uv[1] > 512.0f / GAME_ATLAS_SIZE;
      if (v[0].uv[1] > 512.0f / GAME_ATLAS_SIZE && v[0].uv[1] < 768.0f / GAME_ATLAS_SIZE && fabsf(v[1].uv[0] - v[0].uv[0]) > 0.4f)
        v[3].pos[1] > v[0].pos[1] && v[3].uv[1] < v[0].uv[1] ? upright++ : inverted++;
      for (int k = 0; k < 3; k++) {
        extent = fmaxf(extent, fabsf(v[0].pos[k]));
        finite = finite && isfinite(v[0].pos[k]) && isfinite(v[0].color[k]) && v[0].color[k] >= 0.0f;
        if (!picture && v[0].pos[0] > -20 && v[0].pos[0] < 125 && v[0].pos[2] > -130)
          longest = fmaxf(longest, fmaxf(fabsf(v[1].pos[k] - v[0].pos[k]), fabsf(v[3].pos[k] - v[0].pos[k])));
      }
    }
    printf("  map: %d boxes, %u quads, %d lamps, %d growth steps; signs %u up, %u down; longest edge %.1f m\n", box_count, n, lamp_count, growth_steps, upright, inverted, longest);
    check("map is within its limits", box_count < 4000 && n < 59000 && lamp_count < 120 && growth_steps <= 8 && finite && extent < 400.0f);
    check("shop signs hang the right way up", upright >= 4 && inverted == 0);
    check("textures are not stretched along the route", longest < 6.5f);
  }
  { // every stop of the route, all round: nothing overflows
    uint32_t most_ranges = 0, most_quads = 0, most_dyn = 0;
    bool whole = true;
    for (int i = 0; i < route_count; i++)
      for (int turn = 0; turn < 8; turn++) {
        game_reset_run();
        game_debug_give_item(1 + turn % 3);
        game_debug_set_pose(route[i].pos[0], route[i].pos[1], route[i].pos[2], (float)turn * 0.7854f, 0);
        step_n(&idle, 1);
        game_build_frame(&g_frame, (float)W / (float)H);
        uint32_t quads = 0;
        for (uint32_t r = 0; r < g_frame.solid_count; r++) {
          quads += g_frame.solid[r].count / 6;
          whole = whole && g_frame.solid[r].count % 3 == 0;
        }
        most_quads = quads > most_quads ? quads : most_quads;
        most_ranges = g_frame.solid_count > most_ranges ? g_frame.solid_count : most_ranges;
        for (int c = 0; c < GAME_CHUNKS; c++)
          most_dyn = g_frame.chunk[c].vert_count > most_dyn ? g_frame.chunk[c].vert_count : most_dyn;
      }
    printf("  worst frame: %u static quads in %u ranges, %u vertices in a chunk\n", most_quads, most_ranges, most_dyn);
    check("frames fit their buffers", whole && most_quads > 1000 && most_ranges < GAME_MAX_RANGES && most_dyn < GAME_CHUNK_VERTS - 400);
  }
  { // culling keeps the train when standing beside it
    game_reset_run();
    game_debug_set_pose(90, 34.5f, -112, -0.087f, -0.593f);
    game_build_frame(&g_frame, (float)W / (float)H);
    uint32_t train = 0;
    GameMesh m;
    game_world_mesh(&m);
    for (uint32_t r = 0; r < g_frame.solid_count; r++)
      for (uint32_t i = 0; i < g_frame.solid[r].count; i++) {
        const float *p = m.verts[m.indices[g_frame.solid[r].first + i]].pos;
        train += p[2] < -114.7f && p[2] > -118.3f && p[0] > 91.7f && p[1] > 35.0f;
      }
    check("train stays in the picture when standing beside it", train > 100);
  }
  { // hands stay inside the player's own box, so they never sink into walls
    float far = 0.0f, near = 1e9f;
    for (int item = 1; item <= 3; item++)
      for (int t = 0; t < 90; t++) {
        if (t == 0) {
          game_reset_run();
          step_n(&idle, 30);
          game_debug_give_item(item);
        }
        GameInput in = zero_input();
        in.use_pressed = t == 5;
        in.use_held = t > 5 && t < 60;
        in.look_dx = 0.05f * sinf((float)t);
        game_step(&in, 1.0f / 60.0f);
        game_build_frame(&g_frame, (float)W / (float)H);
        GamePlayerState st = state();
        for (uint32_t i = 0; i < g_frame.chunk[GAME_HAND].vert_count; i++) {
          const float *p = g_frame.chunk[GAME_HAND].verts[i].pos;
          float ahead = (p[0] - st.pos[0]) * sinf(st.yaw) - (p[2] - st.pos[2]) * cosf(st.yaw);
          far = fmaxf(far, ahead);
          near = fminf(near, ahead);
        }
      }
    printf("  hands reach from %.3f to %.3f m ahead\n", near, far);
    check("hands stay within 0.3 m of the eye", far < 0.31f && far > 0.1f);
  }

  printf("checks: %d passed, %d failed\n", passed_, failed_);
  return failed_ ? 1 : 0;
}

static int shoot_one(const char *path, float x, float y, float z, float yaw_deg, float pitch_deg, int item, bool flash, int steps, bool use)
{
  game_reset_run();
  int at = 0; // the last checkpoint a player here would have passed
  for (int i = 0; i < cp_count; i++)
    if (cps[i].pos[1] < y + 1.0f && (cps[i].pos[2] > z - 3.0f || y > 5.0f) && (y < 5.0f || cps[i].pos[0] < x + 3.0f))
      at = i;
  game_debug_teleport_checkpoint(at);
  game_debug_set_pose(x, y, z, yaw_deg * (float)M_PI / 180.0f, pitch_deg * (float)M_PI / 180.0f);
  if (item)
    game_debug_give_item(item);
  GameInput in = zero_input();
  in.flash_pressed = flash;
  game_step(&in, 1.0f / 60.0f);
  in.flash_pressed = false;
  in.use_held = use;
  in.use_pressed = use;
  for (int i = 0; i < steps; i++) {
    game_step(&in, 1.0f / 60.0f);
    in.use_pressed = false;
  }
  game_build_frame(&g_frame, (float)W / (float)H);
  render_frame(&g_frame);
  return write_ppm(path);
}

static int shots(const char *dir)
{
  static const struct {
    const char *name;
    float x, y, z, yaw, pitch;
    int item;
    bool flash;
    int steps;
    bool use;
  } views[] = {
    { "01-hall", 0, 0, 20, 0, 2, 0, false, 25, false },
    { "02-hall-flash", 0, 0, 20, 0, 2, ITEM_EXTINGUISHER, true, 25, false },
    { "03-hall-stairs", 0, 0.1f, -30, 0, 14, 0, false, 25, false },
    { "04-magnit-bridge", -1, 4.5f, -68, 6, 4, ITEM_CROWBAR, false, 25, false },
    { "05-magnit-terrace", -2, 4.5f, -84.5f, 20, 4, 0, false, 25, false },
    { "06-krasnoe-arch", 5, 10.5f, -108, 90, 2, 0, false, 25, false },
    { "07-krasnoe-yard", 25.5f, 10.5f, -108, 78, 6, ITEM_EXTINGUISHER, false, 25, false },
    { "08-scaffold", 37.5f, 15.5f, -101, 90, 14, 0, false, 25, false },
    { "09-east-roof", 47, 32, -108, 70, 0, 0, false, 25, false },
    { "10-svetofor", 63.6f, 32, -108, 70, 4, ITEM_CART, false, 25, false },
    { "11-platform-train", 91, 34.5f, -110.5f, 100, 2, 0, true, 25, false },
    { "12-jet", 0, 0, 4, 0, 0, ITEM_EXTINGUISHER, false, 45, true },
  };
  char path[512];
  for (size_t i = 0; i < sizeof views / sizeof views[0]; i++) {
    snprintf(path, sizeof path, "%s/%s.ppm", dir, views[i].name);
    if (!shoot_one(path, views[i].x, views[i].y, views[i].z, views[i].yaw, views[i].pitch, views[i].item, views[i].flash, views[i].steps, views[i].use))
      return 1;
  }
  return 0;
}

// What the player sees at each waypoint, looking at the next one.
static int walk(const char *dir)
{
  char path[512];
  for (int i = 0; i + 1 < route_count; i++) {
    const float *a = route[i].pos, *b = route[i + 1].pos;
    game_reset_run();
    game_debug_teleport_checkpoint(route[i + 1].leg);
    game_debug_set_pose(a[0], a[1] + 0.02f, a[2], atan2f(b[0] - a[0], a[2] - b[2]), clampf(atan2f(b[1] - a[1], hypotf(b[0] - a[0], b[2] - a[2])), -0.6f, 0.6f));
    step_n(&(GameInput){ 0 }, 8);
    game_build_frame(&g_frame, (float)W / (float)H);
    render_frame(&g_frame);
    snprintf(path, sizeof path, "%s/walk-%02d.ppm", dir, i);
    if (!write_ppm(path))
      return 1;
  }
  return 0;
}

int main(int argc, char **argv)
{
  const char *program = argv[0];
  const char *map_path = NULL;
  if (argc >= 3 && strcmp(argv[1], "--map") == 0) {
    map_path = argv[2]; argc -= 2; argv += 2;
  }
  if (map_path) {
    char message[320];
    if (!game_init_map(map_path, message, sizeof message)) {
      fprintf(stderr, "MAP ERROR: %s: %s\n", map_path, message); return 1;
    }
    printf("MAP OK: %s\n", message);
  } else game_init();
  if (argc >= 3 && strcmp(argv[1], "export-legacy") == 0) {
    LevelError error;
    if (!world_export_legacy(argv[2], &error)) {
      char message[320]; level_error_text(&error, message, sizeof message);
      fprintf(stderr, "EXPORT ERROR: %s\n", message); return 1;
    }
    printf("exported original map to %s\n", argv[2]); return 0;
  }
  if (argc >= 2 && strcmp(argv[1], "inspect") == 0) {
    GameMesh mesh; game_world_mesh(&mesh);
    step_n(&(GameInput){ 0 }, 60);
    GamePlayerState st = state();
    game_build_frame(&g_frame, (float)W / (float)H);
    printf("world: %d boxes, %d lamps, %d checkpoints, %d waypoints, %u quads\n",
           box_count, lamp_count, cp_count, route_count, mesh.index_count / 6);
    printf("spawn: %.3f %.3f %.3f grounded=%d; frame %u solid + %u decal ranges\n",
           st.pos[0], st.pos[1], st.pos[2], st.grounded, g_frame.solid_count, g_frame.decal_count);
    return 0;
  }
  if (argc >= 4 && strcmp(argv[1], "menushot") == 0) {
    game_maps_scan(argv[2]);game_menu_show(true);
    game_build_frame(&g_frame,(float)W/H);render_frame(&g_frame);return !write_ppm(argv[3]);
  }
  if (argc >= 3 && strcmp(argv[1], "mapshot") == 0) {
    step_n(&(GameInput){ 0 }, 30);
    game_build_frame(&g_frame, (float)W / (float)H);
    render_frame(&g_frame); return !write_ppm(argv[2]);
  }
  if (argc >= 3 && strcmp(argv[1], "atlas") == 0) {
    const uint32_t *a = game_atlas();
    FILE *f = fopen(argv[2], "wb");
    if (!f)
      return 1;
    fprintf(f, "P6\n%d %d\n255\n", GAME_ATLAS_SIZE, GAME_ATLAS_SIZE);
    for (int i = 0; i < GAME_ATLAS_SIZE * GAME_ATLAS_SIZE; i++)
      fwrite((unsigned char[3]){ (unsigned char)(a[i] >> 16), (unsigned char)(a[i] >> 8), (unsigned char)a[i] }, 1, 3, f);
    fclose(f);
    return 0;
  }
  if (argc >= 2 && strcmp(argv[1], "selftest") == 0)
    return selftest();
  if (argc >= 3 && strcmp(argv[1], "shots") == 0)
    return shots(argv[2]);
  if (argc >= 3 && strcmp(argv[1], "walk") == 0)
    return walk(argv[2]);
  if (argc >= 8 && strcmp(argv[1], "shoot") == 0)
    return !shoot_one(argv[2], (float)atof(argv[3]), (float)atof(argv[4]), (float)atof(argv[5]), (float)atof(argv[6]), (float)atof(argv[7]),
                      argc >= 9 ? atoi(argv[8]) : 0, argc >= 10 && atoi(argv[9]) != 0, argc >= 11 ? atoi(argv[10]) : 25, argc >= 12 && atoi(argv[11]) != 0);
  fprintf(stderr, "usage: %s [--map <file>] selftest | inspect | menushot <levels-dir> <ppm> | mapshot <ppm> | export-legacy <pmap> | shots <dir> | walk <dir> | atlas <file> | shoot <file> <x y z yaw_deg pitch_deg> [item] [flash] [steps] [use]\n", program);
  return 2;
}
