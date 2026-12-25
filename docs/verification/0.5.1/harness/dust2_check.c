/* Read-only real-map verification. Requires the separately delivered PMAP.
 * Optional second argument is qa.c's read-only walkable-grid CSV.
 * Falling/respawning after walking off an edge is reported separately, not
 * confused with an uncommanded horizontal AABB displacement. */
#include "world.h"
#include <stdio.h>
#include <stdlib.h>

static GamePlayerState state(void) { GamePlayerState s; game_player_state(&s); return s; }
static int exact_repro(void) {
  const int rates[] = {30, 60, 120}; int bad = 0;
  for (unsigned r = 0; r < sizeof rates / sizeof rates[0]; r++) {
    int rate = rates[r]; float dt = 1.f / rate, max_dh = 0;
    game_reset_run(); game_debug_set_pose(-50, .004f, -50, (float)M_PI, 0);
    for (int t = 0; t < rate / 6; t++) game_step(&(GameInput){0}, dt);
    game_poll_events(); GamePlayerState before = state(); bool bounded = true;
    for (int tick = 0; tick < rate * 4; tick++) {
      game_step(&(GameInput){.move_y = 1}, dt); GamePlayerState after = state();
      uint32_t events = game_poll_events();
      float dh = hypotf(after.pos[0] - before.pos[0], after.pos[2] - before.pos[2]);
      max_dh = fmaxf(max_dh, dh);
      if (dh > 5.4f * dt + .002f || (events & EV_RESPAWN) || after.deaths) bounded = false;
      before = after;
    }
    bool ok = bounded && fabsf(before.pos[0] + 50) < .01f && before.pos[2] > -34 &&
              fabsf(before.pos[1] - .8f) < .00001f && before.grounded;
    printf("%s exact upper-tunnel entry %d Hz: max-horizontal-step=%.9g m; end=(%.9g %.9g %.9g), grounded=%d, deaths=%d\n",
           ok ? "PASS" : "FAIL", rate, max_dh, before.pos[0], before.pos[1], before.pos[2], before.grounded, before.deaths);
    if (!ok) bad++;
  }
  return bad;
}
static int sweep(const char *path) {
  FILE *f = fopen(path, "r"); if (!f) return 1;
  int ix, iz, cases = 0, bad = 0, frames = 0, escaped = 0, unsupported = 0;
  float x, y, z, max_dh = 0;
  while (fscanf(f, "%d,%d,%f,%f,%f", &ix, &iz, &x, &y, &z) == 5) {
    if (ix % 2 || iz % 2 || x < -56 || x > -32 || z < -55 || z > 10 || y < -2 || y > 3.3f) continue;
    for (int a = 0; a < 8; a++) {
      game_reset_run(); game_debug_set_pose(x, y + .004f, z, a * (float)M_PI / 4, 0);
      for (int t = 0; t < 5; t++) game_step(&(GameInput){0}, 1.f / 30);
      GamePlayerState before = state();
      if (!before.grounded || fabsf(before.pos[1] - y) > .1f) { unsupported++; continue; }
      game_poll_events(); cases++;
      for (int tick = 0; tick < 90; tick++) {
        game_step(&(GameInput){.move_y = 1}, 1.f / 30); GamePlayerState after = state();
        uint32_t events = game_poll_events(); frames++;
        if ((events & EV_RESPAWN) || after.deaths) { escaped++; break; }
        float dh = hypotf(after.pos[0] - before.pos[0], after.pos[2] - before.pos[2]);
        /* Grounded velocity approaches <=5.4 m/s; air adds <=9*dt m/s.
         * Contacts may shorten movement, never exceed that integration bound. */
        float bound = (fmaxf(hypotf(before.vel[0], before.vel[2]), 5.4f) + 9.f / 30) / 30 + .002f;
        max_dh = fmaxf(max_dh, dh);
        if (dh > bound) {
          bad++;
          if (bad <= 12) printf("UNCOMMANDED: start=(%.4f %.4f %.4f), yaw=%d, tick=%d, horizontal=%.9g > %.9g; before=(%.9g %.9g %.9g), after=(%.9g %.9g %.9g), events=%u\n",
                               x, y, z, a * 45, tick, dh, bound, before.pos[0], before.pos[1], before.pos[2], after.pos[0], after.pos[1], after.pos[2], events);
          break;
        }
        before = after;
      }
    }
  }
  fclose(f);
  printf("%s upper-area sweep: %d supported trajectories, %d frames, %d uncommanded horizontal steps; max-step=%.9g m; %d off-edge respawns, %d unsupported starts excluded\n",
         bad ? "FAIL" : "PASS", cases, frames, bad, max_dh, escaped, unsupported);
  return bad ? 1 : 0;
}
int main(int argc, char **argv) {
  if (argc < 2 || argc > 3) return 2;
  char message[320];
  if (!game_init_map(argv[1], message, sizeof message)) { puts(message); return 1; }
  int bad = exact_repro(); if (argc == 3) bad += sweep(argv[2]);
  return bad ? 1 : 0;
}
