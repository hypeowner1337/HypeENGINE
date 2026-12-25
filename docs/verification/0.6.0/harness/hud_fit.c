/* QA ONLY. Synthetic samples exercise the production HUD text/geometry.
 * No timing or console/FPS measurement is performed. Input PMAP is read-only.
 * gcc -std=gnu17 -O2 -Isrc hud_fit.c HOST_BUILD/libpanelka_core.a -lm -o hud-fit
 */
#define main panelka_host_command_main
#include "host_main.c"
#undef main
#include <stdint.h>

static GameFrame frame;
static unsigned checks, failed;
static void check_fit(const char *name, bool yes) {
  printf("%s: %s\n", yes ? "PASS" : "FAIL", name);
  checks++; failed += !yes;
}
static bool inspect(const char *name) {
  game_debug_show(false);
  game_build_frame(&frame, 16.f / 9);
  uint32_t start = frame.chunk[GAME_HUD].vert_count;
  game_debug_show(true);
  game_build_frame(&frame, 16.f / 9);
  const GameChunk *hud = &frame.chunk[GAME_HUD];
  bool bounds = hud->vert_count > start && hud->vert_count <= GAME_CHUNK_VERTS, raw = true;
  float max_x = 0, max_y = 0;
  for (uint32_t i = start; i < hud->vert_count; i++) {
    const GameVertex *v = &hud->verts[i];
    bounds = bounds && isfinite(v->pos[0]) && isfinite(v->pos[1]) &&
             v->pos[0] >= 56 && v->pos[0] <= 512 &&
             v->pos[1] >= 174 && v->pos[1] <= 296;
    raw = raw && dot3(v->normal, v->normal) == 0;
    max_x = fmaxf(max_x, v->pos[0]); max_y = fmaxf(max_y, v->pos[1]);
  }
  printf("CASE %s: %u appended vertices; bounds right=%.0f bottom=%.0f; panel=(56,174)-(512,296)\n",
         name, hud->vert_count - start, (double)max_x, (double)max_y);
  char message[160];
  snprintf(message, sizeof message, "%s: glyphs/shadows fit the virtual 1280x720 HUD panel", name);
  check_fit(message, bounds);
  snprintf(message, sizeof message, "%s: all appended geometry uses raw HUD shading", name);
  check_fit(message, raw);
  return bounds && raw;
}
static bool capture(const char *prefix, const char *mode) {
  char path[2048];
  int n = snprintf(path, sizeof path, "%s-%s.ppm", prefix, mode);
  if (n < 0 || (size_t)n >= sizeof path) return false;
  render_frame(&frame);
  return write_ppm(path) != 0;
}
int main(int argc, char **argv) {
  if (argc != 3) return 2;
  char message[512];
  if (!game_init_map(argv[1], message, sizeof message)) { fprintf(stderr, "%s\n", message); return 2; }
  game_menu_show(false);
  game_debug_set_pose(-50, .800000012f, -29.1009979f, (float)M_PI, .04f);
  for (int i = 0; i < 8; i++) game_step(&(GameInput){0}, 1.f / 120);
  inspect("waiting: no backend sample");
  if (!capture(argv[2], "waiting")) return 2;
  GameDebugStats sample = { 1000.f / 60, 1.25f, 2.5f, 3.75f, 1387, 125638 };
  game_debug_sample(&sample);
  inspect("synthetic ordinary sample");
  if (!capture(argv[2], "SYNTHETIC")) return 2;
  sample = (GameDebugStats){600, 121.25f, 152.5f, 203.75f, 2017, 199999};
  game_debug_sample(&sample);
  inspect("synthetic slow frame (not physics-clamped)");
  sample = (GameDebugStats){60000, 99999.99f, 99999.99f, 99999.99f, UINT32_MAX, UINT32_MAX};
  game_debug_sample(&sample);
  inspect("synthetic large CPU fields and uint32 counts");
  printf("HUD FIT: %u passed, %u failed. Software/synthetic; NOT hardware performance evidence.\n", checks-failed, failed);
  return failed ? 1 : 0;
}
