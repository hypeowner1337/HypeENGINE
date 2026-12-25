#include "world.h"
#include <stdlib.h>
#include <stdio.h>
int main(int argc,char **argv){
 if(argc<4)return 2;char msg[320];if(!game_init_map(argv[1],msg,sizeof msg)){puts(msg);return 1;}
 if(!strcmp(argv[2],"grid")){
  FILE *out=fopen(argv[3],"w");if(!out)return 2;uint16_t ids[4096];int nodes=0;
  for(int iz=0;iz<=268;iz++)for(int ix=0;ix<=248;ix++){
   float x=-72+ix*.5f,z=-96+iz*.5f,p[3]={x,0,z};
   int count=world_near(V3(x-.34f,-8,z-.34f),V3(x+.34f,12,z+.34f),ids,4096);
   float used[64];int ns=0;
   for(int j=0;j<count;j++){
    Box *b=&boxes[ids[j]];if(!b->solid||b->hidden)continue;float normal[3];float y=box_top(b,p,.32f,normal);
    if(y< -7||y>5.1f||normal[1]<.60f)continue;int duplicate=0;for(int k=0;k<ns;k++)if(fabsf(used[k]-y)<.04f)duplicate=1;
    if(duplicate)continue;if(ns<64)used[ns++]=y;
    float at[3]={x,y+.006f,z};int clear=1;
    for(int k=0;k<count;k++)if(box_touches(&boxes[ids[k]],at,.32f,1.70f)){clear=0;break;}
    if(clear){fprintf(out,"%d,%d,%.4f,%.4f,%.4f\n",ix,iz,x,y,z);nodes++;}
   }
  }
  fclose(out);printf("WALKABLE GRID: %d nodes\n",nodes);return 0;
 }
 if(!strcmp(argv[2],"walk")){
  FILE *in=fopen(argv[3],"r");if(!in)return 2;int n;fscanf(in,"%d",&n);float first[3];if(n<2)return 2;
  fscanf(in,"%f %f %f",&first[0],&first[1],&first[2]);game_debug_set_pose(first[0],first[1]+.01f,first[2],0,0);
  GameInput idle={0};for(int i=0;i<30;i++)game_step(&idle,1.f/60);
  int reached=1,jumps=0;float total=0;
  for(int w=1;w<n;w++){
   float goal[3];fscanf(in,"%f %f %f",&goal[0],&goal[1],&goal[2]);int there=0,stuck=0;float best=1e9f;
   for(int t=0;t<60*8;t++){
    GamePlayerState s;game_player_state(&s);float dx=goal[0]-s.pos[0],dz=goal[2]-s.pos[2],d=hypotf(dx,dz);
    if(d<.16f&&fabsf(s.pos[1]-goal[1])<.6f){there=1;break;}
    if(d<best-.005f){best=d;stuck=0;}else stuck++;
    float turn=atan2f(dx,-dz)-s.yaw;turn-=floorf(turn/(2*M_PI)+.5f)*(2*M_PI);
    GameInput step={0};step.look_dx=clampf(turn,-.3f,.3f);step.move_y=fabsf(turn)<.6f?fminf(.8f,d*2.5f):0;
    if(stuck==90){step.jump=1;jumps++;stuck=0;}
    game_step(&step,1.f/60);total+=1.f/60;
    if(s.deaths)break;
   }
   if(!there){GamePlayerState s;game_player_state(&s);printf("STOP %d/%d: at %.3f %.3f %.3f -> %.3f %.3f %.3f; deaths %d\n",w,n,s.pos[0],s.pos[1],s.pos[2],goal[0],goal[1],goal[2],s.deaths);return 1;}
   reached++;
  }
  GamePlayerState s;game_player_state(&s);printf("WALK PASS: %d/%d points, %.1fs, jumps=%d, deaths=%d, end %.3f %.3f %.3f grounded=%d\n",reached,n,total,jumps,s.deaths,s.pos[0],s.pos[1],s.pos[2],s.grounded);fclose(in);return 0;
 }
 return 2;
}
