#include "model.h"
#include "geometry.h"
#include "assets.h"
#include "catalog.h"
#include "world.h"
#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <direct.h>
#include <process.h>
#define PID() _getpid()
#define MKDIR(p) _mkdir(p)
#define RMDIR(p) _rmdir(p)
#else
#include <sys/stat.h>
#include <unistd.h>
#define PID() getpid()
#define MKDIR(p) mkdir(p,0700)
#define RMDIR(p) rmdir(p)
#endif

static unsigned passed,failed;
static char directory[96],map_path[160];
static GameFrame frame;
#define CHECK(name,test) do {if(test){passed++;printf("PASS: %s\n",name);}else{failed++;fprintf(stderr,"FAIL: %s / line %d\n",name,__LINE__);}}while(0)
static bool closef(float a,float b){return fabsf(a-b)<0.002f;}
static GamePlayerState player(void){GamePlayerState p;game_player_state(&p);return p;}
static void ticks(const GameInput *in,int n){for(int i=0;i<n;i++)game_step(in,1.0f/120);}
static void idle(int n){ticks(&(GameInput){0},n);}
static void path(char out[160],const char *name){snprintf(out,160,"%s/%s",directory,name);}
static bool save_map(const Level *l,const char *file)
{
  LevelError e;bool ok=level_save(file,l,&e);if(!ok)fprintf(stderr,"FIXTURE: %s\n",e.message);return ok;
}
static bool load_game(const Level *l)
{
  char message[320];
  if(!save_map(l,map_path)||!game_init_map(map_path,message,sizeof message)){fprintf(stderr,"FIXTURE LOAD: %s\n",message);return false;}
  return true;
}
static LevelBrush *box(Level *l,const float a[3],const float b[3],int shape)
{
  LevelBrush *o=level_add_brush(l);if(!o)return NULL;
  memcpy(o->min,a,sizeof o->min);memcpy(o->max,b,sizeof o->max);o->shape=(uint8_t)shape;
  for(int k=0;k<6;k++)o->tex[k]=32;
  return o;
}
static void fixture(Level *l)
{
  level_init(l);strcpy(l->name,"Feature fixture");l->fog_density=0.008f;
  level_add_entity(l,LE_SPAWN)->pos[2]=10;
  box(l,V3(-20,-1,-20),V3(20,0,20),LS_BOX);
}
static bool count_quad(const GeoQuad *q,void *ctx)
{
  int *n=ctx;(*n)++;
  for(int j=0;j<4;j++)if(!isfinite(q->p[j][1]))return false;
  return true;
}
static bool text_read(const char *s,Level *l)
{
  char file[160];path(file,"parse.pmap");FILE *f=level_open_utf8(file,true);if(!f)return false;
  fwrite(s,1,strlen(s),f);fclose(f);LevelError e;return level_load(file,l,&e);
}
static void ramps(void)
{
  for(int shape=LS_RAMP_XP;shape<=LS_RAMP_ZN;shape++){
    Level l;fixture(&l);LevelBrush *b=box(&l,V3(-6,0,-6),V3(6,3,6),shape);
    char label[100];float n[3],t=geo_top(b->min,b->max,shape,NULL,0,0,n);
    snprintf(label,sizeof label,"%s: analytical mid-height and slope normal",geo_shape_name(shape));
    CHECK(label,closef(t,1.5f)&&n[1]>0.96f&&n[1]<1);
    int quads=0;geo_visit(b,NULL,count_quad,&quads);CHECK("wedge has five real faces, collapsed sixth omitted",quads==5);
    float distance=0;CHECK("picking hits the ramp plane, not the AABB lid",geo_ray(b,NULL,V3(0,10,0),V3(0,-1,0),&distance)&&closef(distance,8.5f));
    int axis=shape<=LS_RAMP_XN?0:2;float sign=shape==LS_RAMP_XP||shape==LS_RAMP_ZP?1.0f:-1.0f;
    float low[3]={0,1,0};low[axis]=-5.5f*sign;
    CHECK("empty space above low ramp end is not solid",!geo_body_touches(b->min,b->max,shape,NULL,low,0.3f,1.7f));
    low[1]=0.01f;CHECK("low ramp end has solid volume below its surface",geo_body_touches(b->min,b->max,shape,NULL,low,0.3f,1.7f));
    CHECK("ramp runtime fixture loads",load_game(&l));
    float pose[3]={0,0.02f,0};pose[axis]=-7*sign;
    float yaw=axis==0?sign*(float)M_PI*0.5f:sign>0?(float)M_PI:0;
    game_debug_set_pose(pose[0],pose[1],pose[2],yaw,0);idle(60);
    GameInput forward={.move_y=1};int airborne=0;
    for(int i=0;i<500;i++){
      ticks(&forward,1);GamePlayerState p=player();if(!p.grounded)airborne++;
      if(p.pos[axis]*sign>=5.2f)break;
    }
    GamePlayerState top=player();
    snprintf(label,sizeof label,"%s: real player walks UP the incline",geo_shape_name(shape));
    CHECK(label,top.pos[axis]*sign>5.1f&&top.pos[1]>2.7f&&top.grounded&&top.deaths==0);
    snprintf(label,sizeof label,"%s: ascent is continuous, without airborne stair hops",geo_shape_name(shape));
    CHECK(label,airborne<6);
    game_debug_set_pose(top.pos[0],top.pos[1]+0.01f,top.pos[2],yaw+(float)M_PI,0);idle(4);airborne=0;
    float last=player().pos[1];bool monotone=true;
    for(int i=0;i<500;i++){
      ticks(&forward,1);GamePlayerState p=player();if(!p.grounded)airborne++;
      if(p.pos[1]>last+0.08f)monotone=false;
      last=p.pos[1];
      if(p.pos[axis]*sign< -5.4f)break;
    }
    snprintf(label,sizeof label,"%s: walks DOWN, stays grounded and does not climb a ghost AABB",geo_shape_name(shape));
    CHECK(label,player().pos[axis]*sign< -5.3f&&player().pos[1]<0.25f&&player().grounded&&monotone&&airborne<8);
    game_debug_set_pose(0,6,0,yaw,0);idle(200);
    CHECK("jump/fall lands on actual sloped footprint",player().grounded&&closef(player().pos[1],1.575f));
    float start_y=player().pos[1],peak=start_y;game_step(&(GameInput){.jump=true},1.0f/120);
    for(int i=0;i<200;i++){idle(1);peak=fmaxf(peak,player().pos[1]);}
    CHECK("original jump works from and back onto a ramp",peak>start_y+1.5f&&player().grounded&&closef(player().pos[1],start_y));
    pose[axis]=7*sign;pose[1]=0.02f;
    game_debug_set_pose(pose[0],pose[1],pose[2],yaw+(float)M_PI,0);idle(40);ticks(&forward,100);
    CHECK("high end remains a wall, not a step through the ramp",player().pos[axis]*sign>6.29f&&player().pos[1]<0.02f);
    b=&l.brushes[1];b->min[1]=2;b->max[1]=5;CHECK("raised ramp/ceiling fixture loads",load_game(&l));
    game_debug_set_pose(0,0.02f,0,0,0);idle(30);peak=0;game_step(&(GameInput){.jump=true},1.0f/120);
    for(int i=0;i<90;i++){idle(1);peak=fmaxf(peak,player().pos[1]);}
    CHECK("ramp underside blocks the player's head at the actual base",peak>0.2f&&peak<0.302f&&player().grounded);
    level_free(&l);
  }
}
static float volume(const LevelBrush *b){return (b->max[0]-b->min[0])*(b->max[1]-b->min[1])*(b->max[2]-b->min[2]);}
static void hollow(void)
{
  EdDocument d;ed_init(&d);ed_new_level(&d);
  CHECK("hollow source is a normal authored block",ed_make_brush(&d,V3(-4,0,-4),V3(4,4,4),4));
  uint32_t source=d.selected[0];int history=d.undo_count;
  CHECK("Make Hollow replaces selected source with six independent walls",ed_make_hollow(&d,0.25f)&&d.level.brush_count==7&&d.selected_count==6&&!ed_brush(&d,source));
  float sum=0;for(int i=1;i<d.level.brush_count;i++)sum+=volume(&d.level.brushes[i]);
  CHECK("six walls have exact shell volume, no overlapping corner solids",closef(sum,8*4*8-7.5f*3.5f*7.5f));
  LevelError e;CHECK("hollow result passes shared engine validation",level_validate(&d.level,&e)&&world_build_level(&d.level));
  CHECK("hollow interior is actually empty in the game collision grid",!world_blocked(V3(0,2,0))&&world_blocked(V3(-3.9f,2,0))&&world_blocked(V3(0,0.1f,0)));
  CHECK("Make Hollow is exactly one Undo, restoring original stable ID",d.undo_count==history+1&&ed_undo(&d)&&d.level.brush_count==2&&ed_brush(&d,source));
  CHECK("Make Hollow Redo restores all six wall selections",ed_redo(&d)&&d.selected_count==6&&d.level.brush_count==7);
  ed_undo(&d);ed_select(&d,source,false);
  CHECK("negative thickness creates walls outward",ed_make_hollow(&d,-0.25f));
  float lo[3],hi[3];ed_bounds(&d,true,lo,hi);CHECK("outward hollow preserves original interior dimensions",closef(lo[0],-4.25f)&&closef(hi[1],4.25f)&&world_build_level(&d.level)&&!world_blocked(V3(0,2,0)));
  ed_undo(&d);uint64_t revision=d.revision;int brushes=d.level.brush_count;
  CHECK("invalid wall thickness cannot partially replace the map",!ed_make_hollow(&d,2)&&d.revision==revision&&d.level.brush_count==brushes&&!d.pending);
  ed_set_shape(&d,LS_RAMP_XP);revision=d.revision;
  CHECK("Hollow refuses non-box shapes instead of faking a hollow AABB",!ed_make_hollow(&d,0.25f)&&d.revision==revision);
  revision=d.revision;
  CHECK("new blocks cannot reference an unregistered imported material",!ed_make_brush(&d,V3(-1,0,-1),V3(1,1,1),400)&&d.revision==revision);
  CHECK("new ramps cannot reference an unregistered imported material",!ed_make_ramp(&d,V3(-1,0,-1),V3(1,1,1),LS_RAMP_XP,400)&&d.revision==revision);
  ed_free(&d);
}
static void displacements(void)
{
  EdDocument d;ed_init(&d);ed_new_level(&d);
  ed_make_brush(&d,V3(-4,-1,-4),V3(4,0,4),36);uint32_t id=d.selected[0];
  CHECK("Create displacement makes a real separate 5x5 height grid",ed_make_displacement(&d,2)&&d.level.displacement_count==1&&ed_brush(&d,id)->shape==LS_DISPLACEMENT);
  ed_begin(&d);ed_sculpt_drag(&d,id,2,2,1,2.5f);ed_sculpt_drag(&d,id,2,2,2,2.5f);ed_commit(&d);
  LevelBrush *b=ed_brush(&d,id);LevelDisplacement *g=level_displacement(&d.level,id);
  CHECK("vertex drag is snapshot-relative and can raise beyond old brush top",closef(geo_top(b->min,b->max,b->shape,g,0,0,NULL),2)&&closef(b->max[1],2));
  float boundary=g->height[0],peak=geo_top(b->min,b->max,b->shape,g,0,0,NULL);
  CHECK("Subdivide actually doubles and smooths the vertex grid",ed_subdivide(&d)&&(g=level_displacement(&d.level,id))->power==3);
  b=ed_brush(&d,id);
  CHECK("Subdivide rounds a sculpted peak instead of just changing lighting",geo_top(b->min,b->max,b->shape,g,0,0,NULL)<peak-0.1f&&geo_top(b->min,b->max,b->shape,g,0,0,NULL)>0.5f);
  CHECK("Subdivide locks the outer boundary",g->height[0]==boundary);
  int count=0;geo_visit(b,g,count_quad,&count);CHECK("displacement has top grid, skirts and bottom, not a box lid",count==64+32+1);
  bool matches=true;
  for(int j=0;j<19;j++)for(int i=0;i<19;i++){
    float x=-3.95f+7.9f*i/18,z=-3.95f+7.9f*j/18,distance;
    if(!geo_ray(b,g,V3(x,10,z),V3(0,-1,0),&distance)||!closef(10-distance,geo_top(b->min,b->max,b->shape,g,x,z,NULL)))matches=false;
  }
  CHECK("361 ray picks match collision triangle heights, including cell diagonals",matches);
  LevelError e;CHECK("displacement fixture passes schema and runtime load",level_validate(&d.level,&e)&&load_game(&d.level));
  game_debug_set_pose(0,5,0,0,0);idle(220);
  float top=geo_top_max(b->min,b->max,b->shape,g,-0.3f,-0.3f,0.3f,0.3f,NULL);
  CHECK("real player lands on subdivided triangles, with full-footprint support",player().grounded&&closef(player().pos[1],top));
  CHECK("world_floor and world_blocked use displacement shape, not bounding box",closef(world_floor(V3(0,4,0),10),geo_top(b->min,b->max,b->shape,g,0,0,NULL))&&!world_blocked(V3(-3,1.9f,-3)));
  game_debug_set_pose(-5,0.02f,0,(float)M_PI/2,0);idle(40);
  GameInput walk={.move_y=1};float mound_peak=0;int airborne=0;
  for(int i=0;i<360;i++){ticks(&walk,1);GamePlayerState p=player();mound_peak=fmaxf(mound_peak,p.pos[1]);if(!p.grounded)airborne++;if(p.pos[0]>5)break;}
  CHECK("player walks over the rounded displacement and across its floor seam",player().pos[0]>4.9f&&mound_peak>0.6f&&player().grounded&&player().pos[1]<0.02f&&airborne<8);
  CHECK("second Subdivide reaches 17x17",ed_subdivide(&d)&&level_displacement(&d.level,id)->power==4);
  uint64_t revision=d.revision;CHECK("subdivision is bounded, not silently truncated",!ed_subdivide(&d)&&d.revision==revision);
  CHECK("same-resolution Smooth is available at maximum grid size",ed_smooth_displacement(&d)&&level_displacement(&d.level,id)->power==4);
  Level snapshot;level_init(&snapshot);level_clone(&snapshot,&d.level,true);
  ed_undo(&d);ed_redo(&d);CHECK("Undo/Redo owns and restores displacement samples exactly",!memcmp(snapshot.displacements,d.level.displacements,sizeof *snapshot.displacements));
  CHECK("displacement duplication deep-copies samples to a new brush ID",ed_duplicate(&d)&&d.level.displacement_count==2&&d.selected[0]!=id);
  uint32_t copy=d.selected[0];CHECK("deleting displacement removes its grid; undo restores both",ed_delete(&d)&&!level_displacement(&d.level,copy)&&ed_undo(&d)&&level_displacement(&d.level,copy));
  ed_select(&d,id,false);CHECK("shape conversion removes old grid transactionally",ed_set_shape(&d,LS_RAMP_ZN)&&!level_displacement(&d.level,id)&&ed_undo(&d)&&level_displacement(&d.level,id));
  CHECK("PMAP2 displacement roundtrip saves",save_map(&d.level,map_path));
  Level read;level_init(&read);CHECK("PMAP2 displacement samples are bit-exact after reload",level_load(map_path,&read,&e)&&read.displacement_count==2&&
    !memcmp(read.displacements,d.level.displacements,2*sizeof *read.displacements));
  level_free(&read);level_free(&snapshot);ed_free(&d);
}
static void assets(void)
{
  char tile_path[160],sky_path[160],bad_path[160],message[512];path(tile_path,"color.ptx");path(sky_path,"sky.ptx");path(bad_path,"bad.ptx");
  uint32_t *pixels=malloc(1024u*512u*4u);
  for(unsigned i=0;i<1024u*512u;i++)pixels[i]=0xff336699u;
  CHECK("portable PTX writer prepares a console tile",asset_image_write(tile_path,64,64,pixels,message,sizeof message));
  uint32_t *read=NULL;
  CHECK("portable PTX reader reconstructs ARGB independently of CPU endianness",asset_image_read(tile_path,64,64,&read,message,sizeof message)&&read[0]==0xff336699u&&read[4095]==0xff336699u);free(read);
  FILE *f=level_open_utf8(tile_path,false);unsigned char header[12];fread(header,1,sizeof header,f);fclose(f);
  CHECK("PTX bytes have explicit LE dimensions and RGBA pixel order",!memcmp(header,"PTX1\x40\0\x40\0\x33\x66\x99\xff",12));
  CHECK("wrong image dimensions rejected before allocation",!asset_image_read(tile_path,1024,512,&read,message,sizeof message));
  f=level_open_utf8(bad_path,true);fwrite(header,1,sizeof header,f);fclose(f);
  CHECK("truncated prepared texture rejected",!asset_image_read(bad_path,64,64,&read,message,sizeof message));
  CHECK("portable panorama write",asset_image_write(sky_path,1024,512,pixels,message,sizeof message));free(pixels);
  Level l;fixture(&l);l.texture_count=1;l.textures[0].material=400;strcpy(l.textures[0].name,"Imported \"brick\"");strcpy(l.textures[0].path,"color.ptx");
  for(int k=0;k<6;k++)l.brushes[0].tex[k]=400;
  strcpy(l.sky,"sky.ptx");l.sky_yaw=0.5f;
  CHECK("map, custom tile and panorama load together",load_game(&l));
  int x,y,w,h;atlas_rect(400,&x,&y,&w,&h);
  CHECK("imported texture lands in its dedicated non-HUD atlas slot",x==256&&y==832&&w==64&&h==64&&game_atlas()[y*1024+x]==0xff336699u);
  bool bounded=true;
  for(int i=0;i<32;i++){atlas_rect(400+i,&x,&y,&w,&h);if(x<256||x+w>1024||y<832||y+h>1024)bounded=false;}
  CHECK("all 32 custom texture slots stay inside reserved atlas region",bounded);
  CHECK("panorama and its rotation reach the runtime",game_sky_pixels()&&game_sky_pixels()[0]==0xff336699u&&assets_sky_yaw()==0.5f);
  game_build_frame(&frame,16.0f/9);CHECK("panorama has a separate unlit sky render pass",frame.chunk[GAME_SKY].vert_count==40*20*4);
  GamePlayerState before=player();uint32_t color=game_atlas()[832*1024+256];const uint32_t *sky=game_sky_pixels();GameMesh old_mesh;game_world_mesh(&old_mesh);
  strcpy(l.textures[0].path,"missing.ptx");save_map(&l,map_path);
  CHECK("missing asset rejects load rather than quietly showing a wrong texture",!game_init_map(map_path,message,sizeof message));
  GameMesh same;game_world_mesh(&same);
  CHECK("asset failure keeps previous mesh, texture, panorama and player",game_atlas()[832*1024+256]==color&&game_sky_pixels()==sky&&same.vert_count==old_mesh.vert_count&&closef(player().pos[2],before.pos[2]));
  strcpy(l.textures[0].path,"color.ptx");
  CHECK("metadata roundtrip preserves imported asset references and sky yaw",save_map(&l,map_path));
  Level clone;level_init(&clone);LevelError e;
  CHECK("PMAP2 texture/sky fields reload losslessly",level_load(map_path,&clone,&e)&&clone.texture_count==1&&clone.textures[0].material==l.textures[0].material&&!strcmp(clone.textures[0].path,l.textures[0].path)&&!strcmp(clone.textures[0].name,l.textures[0].name)&&!strcmp(clone.sky,l.sky)&&clone.sky_yaw==l.sky_yaw);
  level_free(&clone);
  CHECK("asset paths cannot escape the map folder or address a device/URL",!level_asset_path_valid("../secret.ptx")&&!level_asset_path_valid("C:/asset.ptx")&&!level_asset_path_valid("https://host/a")&&!level_asset_path_valid("assets\\a.ptx")&&!level_asset_path_valid("a/./b.ptx")&&!level_asset_path_valid("a//b.ptx"));
  char resolved[256];CHECK("asset resolution uses MAP parent, not working directory",level_asset_resolve("game:/levels/test.pmap","assets/a.ptx",resolved,sizeof resolved)&&!strcmp(resolved,"game:/levels/assets/a.ptx"));
  LevelBrush *boards=box(&l,V3(5,0,0),V3(7,2,0.2f),LS_BOX);boards->kind=LB_BOARDS;
  LevelEntity *pickup=level_add_entity(&l,LE_PICKUP);pickup->item=1;pickup->pos[0]=5;
  CHECK("last-good world with assets, boards and a pickup loads",load_game(&l));
  idle(60);boxes[1].broken=true;pickups[0].near=true;train_offset=4.5f;
  before=player();sky=game_sky_pixels();game_world_mesh(&old_mesh);
  GameVertex *saved_vertices=malloc((size_t)old_mesh.vert_count*sizeof *saved_vertices);
  uint32_t *saved_indices=malloc((size_t)old_mesh.index_count*sizeof *saved_indices);
  if(!saved_vertices || !saved_indices){fprintf(stderr,"out of memory in regression fixture\n");exit(2);}
  memcpy(saved_vertices,old_mesh.verts,(size_t)old_mesh.vert_count*sizeof *saved_vertices);
  memcpy(saved_indices,old_mesh.indices,(size_t)old_mesh.index_count*sizeof *saved_indices);
  Level over;level_init(&over);level_clone(&over,&l,true);strcpy(over.name,"Must not become active");
  for(int i=0;i<20;i++){LevelBrush *train=box(&over,V3(i*8.0f,0,-14),V3(i*8.0f+6,6,-8),LS_BOX);train->kind=LB_TRAIN;train->fine=4;}
  CHECK("over-budget moving mesh is rejected AFTER schema validation",save_map(&over,map_path)&&!game_init_map(map_path,message,sizeof message)&&strstr(message,"budget"));
  game_world_mesh(&same);
  CHECK("failed mesh load restores the exact last-good vertex/index data",same.vert_count==old_mesh.vert_count&&same.index_count==old_mesh.index_count&&
        !memcmp(saved_vertices,same.verts,(size_t)same.vert_count*sizeof *saved_vertices)&&!memcmp(saved_indices,same.indices,(size_t)same.index_count*sizeof *saved_indices));
  CHECK("failed mesh load preserves broken boards, pickup rearming and train offset",boxes[1].broken&&pickups[0].near&&train_offset==4.5f);
  CHECK("failed mesh load preserves player, map identity, atlas and sky ownership",closef(player().pos[1],before.pos[1])&&closef(player().pos[2],before.pos[2])&&
        !strcmp(game_current_map(),l.name)&&game_atlas()[832*1024+256]==color&&game_sky_pixels()==sky);
  free(saved_vertices);free(saved_indices);level_free(&over);
  game_init();CHECK("embedded fallback clears custom assets explicitly",!game_sky_pixels()&&!game_current_path()[0]);
  level_free(&l);
}
static void parser_and_menu(void)
{
  Level l;level_init(&l);
  CHECK("future PMAP versions are rejected",!text_read("PANELKA_MAP 99\nend\n",&l));
  CHECK("PMAP1 remains readable",text_read("PANELKA_MAP 1\nspawn 1 \"P\" 0 0 0 0\nend\n",&l));
  CHECK("PMAP2 top displacement cannot omit its height grid",!text_read("PANELKA_MAP 2\nbrush 2 \"D\" -1 -1 -1 1 1 1 0 1 0 0 1 0 32 32 32 32 32 32 1 1 1 5\nspawn 1 \"P\" 0 0 0 0\nend\n",&l));
  CHECK("missing displacement height rows are rejected",!text_read("PANELKA_MAP 2\nbrush 2 \"D\" -1 -1 -1 1 1 1 0 1 0 0 1 0 32 32 32 32 32 32 1 1 1 5\ndisplacement 2 2\nheightrow 2 0 1 1 1 1 1\nspawn 1 \"P\" 0 0 0 0\nend\n",&l));
  CHECK("duplicate displacement rows are rejected",!text_read("PANELKA_MAP 2\ndisplacement 2 2\nheightrow 2 0 1 1 1 1 1\nheightrow 2 0 1 1 1 1 1\nspawn 1 \"P\" 0 0 0 0\nend\n",&l));
  CHECK("duplicate sky metadata rejected",!text_read("PANELKA_MAP 2\nsky \"a.ptx\" 0\nsky \"b.ptx\" 0\nspawn 1 \"P\" 0 0 0 0\nend\n",&l));
  level_free(&l);fixture(&l);char a[160],z[160],not_map[160],subdir[160];
  path(a,"a.pmap");path(z,"z.PMAP");path(not_map,"ignore.txt");path(subdir,"directory.pmap");
  save_map(&l,a);save_map(&l,z);FILE *f=level_open_utf8(not_map,true);fputs("not a map",f);fclose(f);MKDIR(subdir);
  LevelCatalog c;CHECK("in-game catalogue enumerates .pmap, ignores folders and other extensions",catalog_scan(&c,directory)&&c.count==5);
  CHECK("catalogue always labels the embedded campaign separately",!c.maps[0].path[0]&&strstr(c.maps[0].name,"резерв"));
  CHECK("catalogue ordering is deterministic",!strcmp(c.maps[1].name,"a")&&!strcmp(c.maps[c.count-1].name,"z"));
  CHECK("missing map directory leaves an explicit embedded entry",!catalog_scan(&c,"no-such-map-folder")&&c.count==1&&!c.maps[0].path[0]);
  game_init_map(a,(char[320]){0},320);game_maps_scan(directory);game_menu_show(true);
  GamePlayerState p=player();ticks(&(GameInput){.move_y=1,.jump=true},120);
  CHECK("map menu pauses simulation and movement",game_menu_open()&&closef(player().pos[2],p.pos[2])&&closef(player().pos[1],p.pos[1]));
  game_build_frame(&frame,16.0f/9);CHECK("map selector is rendered in shared Xbox HUD",frame.chunk[GAME_HUD].vert_count>1000);
  game_step(&(GameInput){.menu_accept=true},1.0f/120);char requested[CATALOG_PATH];
  CHECK("A emits exactly one selected-map load request",game_map_request(requested,sizeof requested)&&!strcmp(requested,a)&&!game_map_request(requested,sizeof requested));
  game_map_complete(false,"test error");CHECK("failed selection keeps menu open and old map identity",game_menu_open()&&!strcmp(game_current_path(),a));
  game_step(&(GameInput){.menu_up=true},1.0f/120);game_step(&(GameInput){.menu_accept=true},1.0f/120);
  CHECK("embedded campaign is an intentional empty-path request",game_map_request(requested,sizeof requested)&&!requested[0]);
  game_init();game_map_complete(true,NULL);CHECK("successful map switch closes menu and resets source label",!game_menu_open()&&!game_current_path()[0]);
  game_step(&(GameInput){.menu_pressed=true},1.0f/120);CHECK("START opens selector during a run",game_menu_open());
  game_step(&(GameInput){.menu_cancel=true},1.0f/120);CHECK("B resumes without changing map",!game_menu_open());
  game_debug_set_pose(4,3,6,0,0);game_debug_give_item(ITEM_CROWBAR);int deaths=player().deaths;
  game_menu_show(true);game_step(&(GameInput){.restart_pressed=true},1.0f/120);
  CHECK("menu X preserves original checkpoint-respawn/item/death semantics",!game_menu_open()&&closef(player().pos[0],cps[0].pos[0])&&
        closef(player().pos[2],cps[0].pos[2])&&player().item==ITEM_CROWBAR&&player().deaths==deaths+1);

  char cap_path[160];
  for(int i=39;i>=0;i--){char name[32];snprintf(name,sizeof name,"cap%02d.pmap",i);path(cap_path,name);f=level_open_utf8(cap_path,true);fclose(f);}
  CHECK("full catalogue keeps the same first 31 filenames, plus embedded fallback",catalog_scan(&c,directory)&&c.count==CATALOG_MAX_MAPS&&!strcmp(c.maps[1].name,"a")&&!strcmp(c.maps[31].name,"cap29"));
  LevelCatalog reverse=c;
  for(int i=39;i>=0;i--){char name[32];snprintf(name,sizeof name,"cap%02d.pmap",i);path(cap_path,name);remove(cap_path);}
  for(int i=0;i<40;i++){char name[32];snprintf(name,sizeof name,"cap%02d.pmap",i);path(cap_path,name);f=level_open_utf8(cap_path,true);fclose(f);}
  bool equal=catalog_scan(&c,directory)&&c.count==reverse.count;
  for(int i=0;i<c.count;i++)if(strcmp(c.maps[i].path,reverse.maps[i].path))equal=false;
  CHECK("catalogue cap does not depend on directory creation/enumeration order",equal);
  for(int i=0;i<40;i++){char name[32];snprintf(name,sizeof name,"cap%02d.pmap",i);path(cap_path,name);remove(cap_path);}
  remove(a);remove(z);remove(not_map);RMDIR(subdir);level_free(&l);
}
int main(void)
{
  snprintf(directory,sizeof directory,"feature-tests-%lu",(unsigned long)PID());
  if(MKDIR(directory)){perror("fixture directory");return 2;}path(map_path,"fixture.pmap");
  ramps();hollow();displacements();assets();parser_and_menu();
  static const char *const files[]={"fixture.pmap","parse.pmap","color.ptx","sky.ptx","bad.ptx"};
  for(unsigned i=0;i<sizeof files/sizeof files[0];i++){char file[160];path(file,files[i]);remove(file);}RMDIR(directory);
  printf("feature checks: %u passed, %u failed\n",passed,failed);return failed?1:0;
}
