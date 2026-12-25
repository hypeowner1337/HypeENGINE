/* Test the software shader mirror and real HUD builder, not GPU timing.
 * Including the host source keeps the tests on the same shade() implementation. */
#define main panelka_host_command_main
#include "../src/host_main.c"
#undef main
#include <float.h>

static unsigned ok_count, bad_count;
static void check_p(const char *name, bool yes) {
  printf("%s: %s\n",yes?"PASS":"FAIL",name);ok_count+=yes;bad_count+=!yes;
}
static bool close_p(float a,float b) { return fabsf(a-b)<2e-5f; }
static GameFrame debug_frame, plain_frame;
int main(void) {
  GameDebugStats s={0};
  check_p("debug visible by default in title core",game_debug_visible());
  check_p("no invented performance sample before backend submits",!game_debug_stats(&s));
  game_debug_sample(NULL);s.frame_ms=NAN;game_debug_sample(&s);
  s.frame_ms=0;game_debug_sample(&s);s.frame_ms=-1;game_debug_sample(&s);
  check_p("null/NaN/nonpositive frame samples rejected",!game_debug_stats(NULL));
  s=(GameDebugStats){16.7f,-1,1,1,12,134};game_debug_sample(&s);
  s.logic_ms=1;s.build_ms=INFINITY;game_debug_sample(&s);s.build_ms=1;s.submit_ms=NAN;game_debug_sample(&s);
  check_p("invalid CPU metrics rejected",!game_debug_stats(NULL));
  s=(GameDebugStats){600,1.25f,2.5f,3.75f,1387,125638};game_debug_sample(&s);
  GameDebugStats got;bool sampled=game_debug_stats(&got);
  check_p("slow frame interval is not physics-clamped to 50ms",sampled && got.frame_ms==600);
  check_p("backend CPU metrics and counts retained exactly",sampled && got.logic_ms==1.25f && got.build_ms==2.5f && got.submit_ms==3.75f && got.draw_calls==1387 && got.triangles==125638);
  s.frame_ms=INFINITY;game_debug_sample(&s);game_debug_stats(&got);
  check_p("bad sample cannot replace last good one",got.frame_ms==600);

  game_init();GamePlayerState before,after;game_player_state(&before);
  game_menu_show(true);GameInput in={.debug_pressed=true,.move_y=1};game_step(&in,1.f/120);
  check_p("debug toggle also works with map menu paused",!game_debug_visible());
  game_player_state(&after);check_p("debug toggle does not unpause simulation",!memcmp(after.pos,before.pos,sizeof after.pos) && !memcmp(after.vel,before.vel,sizeof after.vel));
  game_step(&(GameInput){0},1.f/120);check_p("no edge means no repeated toggle",!game_debug_visible());
  game_step(&in,1.f/120);check_p("second debug edge restores overlay",game_debug_visible());game_menu_show(false);
  game_build_frame(&debug_frame,16.f/9);game_debug_show(false);game_build_frame(&plain_frame,16.f/9);
  bool same=debug_frame.solid_count==plain_frame.solid_count && debug_frame.decal_count==plain_frame.decal_count;
  for(int i=0;i<GAME_CHUNKS;i++)if(i!=GAME_HUD) {
    const GameChunk *a=&debug_frame.chunk[i],*b=&plain_frame.chunk[i];
    same=same && a->vert_count==b->vert_count && a->index_count==b->index_count &&
      !memcmp(a->verts,b->verts,a->vert_count*sizeof *a->verts) && !memcmp(a->indices,b->indices,a->index_count*sizeof *a->indices);
  }
  check_p("debug only adds HUD, not world/decal/hand/FX geometry",same);
  check_p("overlay is actual bounded HUD geometry",debug_frame.chunk[GAME_HUD].index_count>plain_frame.chunk[GAME_HUD].index_count && debug_frame.chunk[GAME_HUD].vert_count<=GAME_CHUNK_VERTS);
  bool raw=true;const GameChunk *hud=&debug_frame.chunk[GAME_HUD];
  for(uint32_t i=plain_frame.chunk[GAME_HUD].vert_count;i<hud->vert_count;i++)raw=raw && dot3(hud->verts[i].normal,hud->verts[i].normal)==0;
  check_p("debug glyphs use unquantized HUD sentinel",raw);
  game_player_state(&after);check_p("overlay build preserves authored fog density",after.fog_density==before.fog_density);

  bool range=true,quant=true,period=true;unsigned levels=0;bool seen[32]={0};
  for(int c=0;c<256;c++)for(int y=0;y<4;y++)for(int x=0;x<4;x++) {
    float a=retro_channel((float)c/255,x,y);int q=(int)roundf(a*31);
    range=range && a>=0 && a<=1;quant=quant && close_p(a*31,roundf(a*31));
    period=period && a==retro_channel((float)c/255,x+4,y+8);seen[q]=true;
  }
  for(int i=0;i<32;i++)levels+=seen[i];
  check_p("RGB555 mirror remains in range",range);check_p("RGB555 has exactly 32 levels/channel",quant && levels==32);
  check_p("ordered pattern repeats every 4 pixels",period);
  check_p("negative pixel coordinates use same periodic cell",retro_channel(.5f,-1,-1)==retro_channel(.5f,3,3));
  check_p("dither changes neighbouring midtone levels",retro_channel(.5f,0,0)!=retro_channel(.5f,3,0));
  check_p("black/white endpoints preserved",retro_channel(-1,1,1)==0 && retro_channel(2,0,0)==1 && retro_channel(0,1,1)==0 && retro_channel(1,0,0)==1);

  float at[ATTRS]={0},o[4],again[4];
  at[A_U]=.5f/GAME_ATLAS_SIZE;at[A_V]=.5f/GAME_ATLAS_SIZE;
  at[A_R]=.537f;at[A_G]=.621f;at[A_B]=.483f;at[A_A]=.437f;
  at[A_WX]=4;at[A_WY]=2;at[A_WZ]=-10;
  memset(cam_eye,0,sizeof cam_eye);memset(cam_fwd,0,sizeof cam_fwd);cam_fwd[2]=-1;
  fog_density=.036f;flash_on=false;sky_pass=false;
  uint32_t t=game_atlas()[0];float tex[4]={(float)((t>>16)&255)/255,(float)((t>>8)&255)/255,(float)(t&255)/255,(float)(t>>24)/255};
  shade(at,o,0,0);shade(at,again,3,0);
  bool exact=true;for(int k=0;k<3;k++)exact=exact && close_p(o[k],tex[k]*at[A_R+k]*tex[3]*at[A_A]);
  check_p("HUD/raw shade unchanged and not dithered",exact && !memcmp(o,again,sizeof o) && close_p(o[3],tex[3]*at[A_A]));
  at[A_NY]=1;bool world=true;
  for(int y=0;y<4;y++)for(int x=0;x<4;x++) {
    shade(at,o,x,y);for(int k=0;k<3;k++)world=world && close_p(o[k]*31,roundf(o[k]*31));
    world=world && o[3]==1;
  }
  check_p("opaque lit-world shade is RGB555 after lighting/fog",world);
  flash_on=true;shade(at,o,0,0);world=o[3]==1;
  for(int k=0;k<3;k++)world=world && close_p(o[k]*31,roundf(o[k]*31));
  check_p("flashlight remains before world quantization",world);
  at[A_NY]=3;shade(at,o,0,0);shade(at,again,3,0);
  check_p("decal/smoke premultiplied alpha is preserved",!memcmp(o,again,sizeof o) && close_p(o[3],tex[3]*at[A_A]));
  at[A_NY]=5;shade(at,o,0,0);shade(at,again,3,0);
  check_p("additive glow retains zero output alpha",!memcmp(o,again,sizeof o) && o[3]==0);
  at[A_NY]=-2;shade(at,o,0,0);shade(at,again,3,0);
  check_p("observer silhouette branch stays unchanged",!memcmp(o,again,sizeof o) && o[3]==1);
  uint32_t light_pixels[16 * 16];
  for (unsigned i = 0; i < 16 * 16; i++) light_pixels[i] = 0xff204060u;
  host_lightmap = (LevelBake){ .width = 16, .height = 16, .pixels = light_pixels };
  at[A_NY]=1;at[A_LU]=at[A_LV]=.5f;fog_density=0;flash_on=false;
  shade(at,o,1,1);bool lm=true;
  for(int k=0;k<3;k++) {
    float factor=(float)((light_pixels[0]>>(16-k*8))&255)*(2.f/255);
    lm=lm && close_p(o[k],retro_channel(tex[k]*at[A_R+k]*factor,1,1));
  }
  check_p("separate bilinear lightmap multiplies base tint before retro quantization",lm && o[3]==1);
  at[A_NY]=0;shade(at,o,1,1);at[A_LU]=at[A_LV]=0;shade(at,again,1,1);
  check_p("raw HUD/hands ignore lightmap even with stray light UVs",!memcmp(o,again,sizeof o));
  at[A_NY]=1;at[A_LU]=at[A_LV]=.5f;
  for(unsigned i=0;i<16*16;i++)light_pixels[i]=0xff000000u;
  at[A_WX]=at[A_WY]=0;at[A_WZ]=-2;at[A_NY]=0;at[A_NZ]=1;
  flash_on=false;shade(at,o,0,0);flash_on=true;shade(at,again,0,0);
  check_p("flashlight still illuminates a black baked shadow",again[0]+again[1]+again[2]>o[0]+o[1]+o[2]);
  check_p("new GameVertex keeps legacy prefix and adds TEXCOORD2 at byte48",sizeof(GameVertex)==56 && (char*)debug_frame.chunk[0].verts[0].light_uv-(char*)&debug_frame.chunk[0].verts[0]==48);
  memset(&host_lightmap,0,sizeof host_lightmap);
  game_debug_show(true);
  printf("PRESENTATION: %u passed, %u failed\n",ok_count,bad_count);return bad_count?1:0;
}
