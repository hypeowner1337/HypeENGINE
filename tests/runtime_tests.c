#include "world.h"
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <process.h>
#define TEST_PID() _getpid()
#else
#include <unistd.h>
#define TEST_PID() getpid()
#endif

static unsigned passed,failed;
static GameFrame frame;
#define CHECK(name,expr) do {if(expr){passed++;printf("PASS: %s\n",name);}else{failed++;fprintf(stderr,"FAIL: %s (line %d)\n",name,__LINE__);}}while(0)
static void idle(int n){for(int i=0;i<n;i++)game_step(&(GameInput){0},1.0f/120.0f);}
static GamePlayerState player(void){GamePlayerState p;game_player_state(&p);return p;}
static bool save(Level *l,const char *path){LevelError e;bool ok=level_save(path,l,&e);if(!ok)fprintf(stderr,"fixture error: %s\n",e.message);return ok;}
int main(int argc,char **argv)
{
  if(argc!=2)return 2;
  char message[320],path[256];snprintf(path,sizeof path,"runtime-test-%lu.pmap",(unsigned long)TEST_PID());
  CHECK("workshop loads through public game API",game_init_map(argv[1],message,sizeof message));
  idle(120);GamePlayerState p=player();
  CHECK("external spawn is grounded",p.grounded&&fabsf(p.pos[1])<0.02f&&fabsf(p.pos[2]-14)<0.02f);
  CHECK("external environment applies",fabsf(p.fog_density-0.018f)<0.00001f&&cp_count==2&&lamp_count==6&&route_count==4);
  float peak=p.pos[1];GameInput jump={.jump=true};game_step(&jump,1.0f/120.0f);
  for(int i=0;i<160;i++){idle(1);p=player();if(p.pos[1]>peak)peak=p.pos[1];}
  CHECK("original jump physics works on authored geometry",peak>1.5f&&player().grounded);
  game_debug_set_pose(3.7f,0.57f,13.8f,0,0);idle(2);
  CHECK("authored pickup uses original item system",player().item==ITEM_CROWBAR);
  game_reset_run();CHECK("reset respects external spawn",fabsf(player().pos[2]-14)<0.001f&&player().item==ITEM_NONE);
  game_debug_set_pose(0,0.02f,-9,0,0);idle(1);
  CHECK("authored checkpoint advances",player().checkpoint==1);
  game_debug_set_pose(0,0.02f,-17.5f,0,0);idle(1);CHECK("generic authored exit completes the level",player().won);
  float goal_x=player().pos[0],goal_z=player().pos[2];idle(600);
  CHECK("generic finish does not invoke hardcoded train ride",player().won&&fabsf(player().pos[0]-goal_x)<0.01f&&fabsf(player().pos[2]-goal_z)<0.01f&&train_offset==0);

  Level l;level_init(&l);l.kill_y=-25;
  LevelBrush *b=level_add_brush(&l);memcpy(b->min,(float[3]){-6,-21,-6},sizeof b->min);memcpy(b->max,(float[3]){6,-20,6},sizeof b->max);
  for(int k=0;k<6;k++)b->tex[k]=32;
  LevelEntity *cp=level_add_entity(&l,LE_CHECKPOINT);memcpy(cp->pos,(float[3]){4,-20,4},sizeof cp->pos);
  LevelEntity *spawn=level_add_entity(&l,LE_SPAWN);spawn->pos[1]=-20;
  CHECK("empty-route fixture saves",save(&l,path));
  CHECK("map with no route and no goal loads",game_init_map(path,message,sizeof message));idle(180);
  p=player();CHECK("custom kill plane replaces legacy -10 threshold",p.grounded&&p.pos[1]==-20&&p.deaths==0&&!p.won);
  CHECK("spawn remains checkpoint zero even if written after checkpoint entity",cps[0].pos[1]==-20&&cps[0].pos[0]==0&&cp_count==2);
  game_build_frame(&frame,16.0f/9.0f);float target[3];
  CHECK("empty route is safe for physics, HUD and marker",!game_debug_target(target)&&frame.chunk[GAME_HUD].vert_count>0);
  game_debug_set_pose(0,-26,0,0,0);idle(1);
  CHECK("custom kill plane respawns at authored start",player().deaths==1&&fabsf(player().pos[1]+19.98f)<0.01f);
  GameMesh before,after;game_world_mesh(&before);p=player();
  CHECK("missing map reports failure instead of success",!game_init_map("missing-map-12345.pmap",message,sizeof message));
  game_world_mesh(&after);CHECK("failed parse keeps previous live map and player",before.vert_count==after.vert_count&&player().deaths==p.deaths&&cps[0].pos[1]==-20);
  Level oversized;level_init(&oversized);level_add_entity(&oversized,LE_SPAWN);
  b=level_add_brush(&oversized);memcpy(b->min,(float[3]){-250,-1,-250},sizeof b->min);memcpy(b->max,(float[3]){250,0,250},sizeof b->max);b->fine=2;
  CHECK("over-mesh fixture passes structural validation",save(&oversized,path));
  CHECK("engine rejects mesh overflow instead of clipping or overrunning",!game_init_map(path,message,sizeof message));
  game_world_mesh(&after);CHECK("budget failure rebuilds last good map",before.vert_count==after.vert_count&&cps[0].pos[1]==-20&&route_count==0);
  game_build_frame(&frame,16.0f/9.0f);CHECK("rollback world is still renderable",frame.solid_count>0);
  level_free(&oversized);
  for(int i=0;i<6;i++){CHECK("repeated external load",game_init_map(argv[1],message,sizeof message));idle(2);}
  game_init();CHECK("embedded fallback restores complete original map",cp_count==7&&route_count==22&&box_count==1881&&observer_count==5&&level_legacy_objectives);
  level_free(&l);remove(path);
  printf("runtime checks: %u passed, %u failed\n",passed,failed);return failed?1:0;
}
