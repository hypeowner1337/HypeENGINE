/* Diagnostic only: no map / engine / release writes. */
#include "world.h"
#include <stdio.h>
static void report(int tick, const char *which) {
 GamePlayerState s;game_player_state(&s);
 printf("%d %s pos=(%.9g %.9g %.9g) y_hex=%a vel=(%.9g %.9g %.9g) grounded=%d\n",tick,which,s.pos[0],s.pos[1],s.pos[2],s.pos[1],s.vel[0],s.vel[1],s.vel[2],s.grounded);
 for(int j=0;j<box_count;j++) {
  Box *b=&boxes[j];if(!b->source || (b->source->id!=334 && b->source->id!=235))continue;
  float top=box_top(b,s.pos,.3f,NULL);
  printf("  brush=%u maxY=%.9g/%a top=%.9g/%a touches=%d\n",b->source->id,b->max[1],b->max[1],top,top,box_touches(b,s.pos,.3f,1.7f));
 }
}
int main(int argc,char **argv){
 if(argc!=2)return 2;char message[320];if(!game_init_map(argv[1],message,sizeof message)){puts(message);return 1;}
 game_reset_run();game_debug_set_pose(-50,.004f,-50,(float)M_PI,0);
 GameInput idle={0};for(int i=0;i<5;i++)game_step(&idle,1.f/30);
 for(int tick=0;tick<=87;tick++){
  if(tick>=83)report(tick,"before");
  GameInput forward={.move_y=1};game_step(&forward,1.f/30);
  if(tick>=83)report(tick,"after");
 }
 return 0;
}
