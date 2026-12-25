/* Software-only style capture, NOT Xbox/Xenia evidence or an FPS measurement.
 * Reuses production host shade(). Never modifies the input PMAP/assets.
 * The baseline build may supply HOST_SOURCE and -DOLD_CORE=1 to link 0.5.1.
 */
#ifndef HOST_SOURCE
#define HOST_SOURCE "host_main.c"
#endif
#define main panelka_host_cli_main
#include HOST_SOURCE
#undef main
int main(int argc,char **argv) {
  if(argc!=3)return 2;
  char message[512];
  if(!game_init_map(argv[1],message,sizeof message)){fprintf(stderr,"%s\n",message);return 2;}
#ifndef OLD_CORE
  game_debug_show(false);
#endif
  game_menu_show(false);
  game_debug_set_pose(-50,.800000012f,-29.1009979f,(float)M_PI,.04f);
  for(int i=0;i<8;i++)game_step(&(GameInput){0},1.f/120);
  static GameFrame frame;
  game_build_frame(&frame,(float)W/H);render_frame(&frame);
  if(!write_ppm(argv[2]))return 1;
  fprintf(stderr,"SOFTWARE style capture; no hardware performance sample.\n");
  return 0;
}
