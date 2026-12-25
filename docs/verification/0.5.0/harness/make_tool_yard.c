#include "model.h"
#include "poly.h"
#include "geometry.h"
#include "world.h"
#include <stdlib.h>
#include <string.h>
#define OK(x) do{if(!(x)){fprintf(stderr,"generator failed: %s\n",#x);exit(1);}}while(0)
static void name(EdDocument *d,const char *s){strncpy(ed_brush(d,d->selected[0])->name,s,LEVEL_NAME_SIZE-1);}
int main(int argc,char **argv)
{
  if(argc!=2)return 2;FILE *exists=fopen(argv[1],"rb");if(exists){fclose(exists);fprintf(stderr,"Refusing to replace authored map\n");return 3;}
  EdDocument d;ed_init(&d);OK(ed_new_level(&d));strcpy(d.level.name,"Tool Yard - convex workshop");strcpy(d.level.objective,"ИССЛЕДУЙ МАСТЕРСКУЮ ГЕОМЕТРИИ");
  d.level.fog_density=0.006f;d.level.kill_y=-12;d.level.texture_count=2;
  d.level.textures[0]=(LevelTexture){.material=400,.name="Yard sandstone",.path="assets/yard_sandstone.ptx"};
  d.level.textures[1]=(LevelTexture){.material=401,.name="Yard sand",.path="assets/yard_sand.ptx"};
  strcpy(d.level.sky,"assets/yard_sky.ptx");
  LevelBrush *floor=&d.level.brushes[0];memcpy(floor->min,V3(-20,-0.5f,-20),sizeof floor->min);memcpy(floor->max,V3(20,0,20),sizeof floor->max);strcpy(floor->name,"Workshop ground");for(int f=0;f<6;f++)floor->tex[f]=401;
  d.level.entities[0].pos[2]=16;
  OK(ed_make_cylinder(&d,V3(-10,0,-2),V3(-6,4,2),1,16,400));name(&d,"CYLINDER / 16 sides / Y");
  OK(ed_make_cylinder(&d,V3(6,1,-5),V3(10,5,1),2,12,50));name(&d,"CYLINDER / horizontal Z");
  OK(ed_make_brush(&d,V3(5,0,7),V3(9,3,11),400));OK(ed_bevel(&d,0.45f,3));name(&d,"BEVEL / all edges / radius 0.45 / 3 segments");
  OK(ed_make_brush(&d,V3(-4,0,7),V3(0,2,11),4));uint32_t first=d.selected[0];OK(ed_clip_selection(&d,V3(1,0,0.65f),3.85f,2));uint32_t second=d.selected[1];
  ed_select(&d,first,false);ed_begin(&d);ed_translate(&d,V3(-0.18f,0,0));ed_commit(&d);name(&d,"CLIP / back half / real cap");
  ed_select(&d,second,false);ed_begin(&d);ed_translate(&d,V3(0.18f,0,0));ed_commit(&d);name(&d,"CLIP / front half / real cap");
  OK(ed_make_brush(&d,V3(-3,4,-7),V3(3,4.8f,-4),50));ed_begin(&d);OK(ed_rotate_drag(&d,2,18));ed_commit(&d);name(&d,"ROTATE / tilted beam 18 degrees");
  OK(ed_make_brush(&d,V3(-12,0,-9),V3(-7,3,-6),3));uint32_t vertex=d.selected[0];LevelConvex poly;OK(poly_from_brush(ed_brush(&d,vertex),&poly));bool moved[POLY_MAX_VERTS]={0};
  for(int i=0;i<poly.vertex_count;i++)if(poly.vertex[i][1]>2.9f&&poly.vertex[i][0]>-7.1f)moved[i]=true;
  ed_begin(&d);OK(ed_vertex_drag(&d,vertex,moved,V3(1,1,0)));ed_commit(&d);name(&d,"VERTEX / custom convex wall");
  OK(ed_make_brush(&d,V3(-15,-0.3f,6),V3(-7,0,14),401));OK(ed_make_displacement(&d,3));ed_begin(&d);OK(ed_sculpt_area(&d,-11,10,3.5f,1.4f,0,0,true));ed_commit(&d);OK(ed_subdivide(&d));name(&d,"SCULPT / radius brush / 17 x 17");
  OK(ed_make_brush(&d,V3(-4,0,-12),V3(4,3,-11.5f),4));uint32_t wall=d.selected[0];
  LevelUV uv={.enabled=1,.scale={0.5f,0.5f},.offset={16,0},.rotation=30};OK(ed_face_apply(&d,wall,4,400,&uv,0));name(&d,"FACE UV / front sandstone 30 degrees");
  OK(ed_make_ramp(&d,V3(-3,0,-3),V3(3,2.5f,3),LS_RAMP_ZN,400));name(&d,"Ramp to rotated beam");
  OK(ed_make_brush(&d,V3(-20,0,-20),V3(20,0.5f,-19.7f),400));name(&d,"North curb");
  OK(ed_make_brush(&d,V3(-20,0,19.7f),V3(20,0.5f,20),400));name(&d,"South curb");
  OK(ed_make_brush(&d,V3(-20,0,-19.7f),V3(-19.7f,0.5f,19.7f),400));name(&d,"West curb");
  OK(ed_make_brush(&d,V3(19.7f,0,-19.7f),V3(20,0.5f,19.7f),400));name(&d,"East curb");
  for(int i=0;i<3;i++){OK(ed_make_entity(&d,LE_LIGHT,V3((i-1)*10,6,0)));LevelEntity *e=ed_entity(&d,d.selected[0]);e->radius=16;e->shaft=0;}
  for(int i=0;i<3;i++)OK(ed_make_entity(&d,LE_PICKUP,V3((i-1)*1.5f,1,14)));
  for(int i=0;i<3;i++){LevelEntity *e=&d.level.entities[d.level.entity_count-3+i];e->item=i+1;}
  OK(ed_make_entity(&d,LE_GOAL,V3(0,0.05f,-16)));strcpy(ed_entity(&d,d.selected[0])->name,"Finish / north exit");
  LevelError error;OK(level_validate(&d.level,&error));OK(world_build_level(&d.level));GameMesh mesh;game_world_mesh(&mesh);
  OK(level_save(argv[1],&d.level,&error));printf("TOOL YARD: %d brushes, %d entities, %d convex, %d displacement, %u quads\n",d.level.brush_count,d.level.entity_count,d.level.convex_count,d.level.displacement_count,mesh.index_count/6);
  ed_free(&d);return 0;
}
